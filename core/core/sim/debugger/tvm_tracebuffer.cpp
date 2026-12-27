#include "tvm_tracebuffer.hpp"
#include <algorithm>
#include <bit>
#include <array>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <iterator>
#include <tuple>
#include <fmt/format.h>
#include "core/ds/hash/fnv.hpp"
#include "core/math/bitmanip/leb128.hpp"
#include "core/sim/api/trace.hpp"
#include "core/sim/debugger/tvm_encoding.hpp"

namespace tvm {

// Ensure that the concept is modeled as expected.
static_assert(std::input_iterator<TraceBuffer::Iterator>);
static_assert(std::bidirectional_iterator<TraceBuffer::Iterator>);

// --- Node ---

void TraceBuffer::Node::reset(pepp::bts::BufferManager &mgr) {
  // acknowledge() is the only caller, and it already ensures that all recordings are closed. This is just being
  // defensive.
  assert(open == 0 && "reset() of a slot with open recordings");
  if (code) code->clear();
  // Return pages to pool while keeping the map entries
  for (auto &[initiator, chain] : data)
    if (chain) chain->clear(), chain->poison();
  // Return location buffer to pool rather than retaining it. After being reset, it's UB to access this node anyway,
  // and allowing the buffer to re-use this data should lower total occupancy of the ring.
  // Re-acquired on the next reservation.
  if (locations) {
    mgr.free_buffer(locations->id());
    locations = nullptr;
  }
  count = 0;
  groups = 0;
  last_emitted = {};
  // Cursors can no longer point to this node, and this node can be used by begin().
  slot = NO_SLOT;
}

// --- Construction / Destruction ---

TraceBuffer::TraceBuffer(std::shared_ptr<pepp::bts::BufferManager> mgr, size_t ring_size) : _mgr(std::move(mgr)) {
  // Slot lookups mask with ring_size - 1, which only works for a power of two, and an empty ring would have no node to
  // find at all. Refuse either here, where the cause is still visible, rather than index out of bounds on first use.
  if (!std::has_single_bit(ring_size)) throw std::invalid_argument("TraceBuffer: ring_size must be a power of two");
  _ring.resize(ring_size);
  _ring_mask = ring_size - 1;
  // Eagerly allocate chains, and defer to clear() to populate initial data
  for (auto &node : _ring) {
    node.code = _mgr->alloc_chain();
    // Lazily allocate node.data to avoid paying for all devices up front.
    // Also lazily allocate node.locations, which is a full 64KiB buffer that is only needed if we enable tracing.
  }
  _stencils = _mgr->alloc_chain();
  clear();
}


void TraceBuffer::trace(Device::ID device, bool enabled) {
  _traced[device.value] = enabled;
  // Try to push the cached change to the device.
  if (auto traceable = find_traceable(device); traceable) traceable->on_traced_changed(enabled);
}

TraceBuffer::~TraceBuffer() noexcept {
  for (auto &node : _ring) {
    if (node.locations) _mgr->free_buffer(node.locations->id());
  }
}

void TraceBuffer::set_traceable_finder(TraceableFinder finder) { _finder = std::move(finder); }

Traceable *TraceBuffer::find_traceable(Device::ID initiator) const { return _finder ? _finder(initiator) : nullptr; }

// --- Recording lifecycle ---

Recording *TraceBuffer::find_recording(Device::ID initiator) {
  // One recording is open at a time, so this is a pointer test rather than a lookup. Asking for a closed recording
  // has to come back empty: a write that arrives outside any instruction would otherwise append its payload to a
  // finished record, charged to the footprint and reserved in the ring but referenced by no commit.
  return _open != nullptr && _open->id == initiator ? _open : nullptr;
}

pepp::bts::BufferChain &TraceBuffer::data_chain(Recording &rec) {
  // Resolved on first use and then retained. The recording pinned its slot at begin(), so we do not need to re-resolve.
  if (rec.chain == nullptr) {
    auto &slot = node_at(rec.slot).data[rec.id];
    if (!slot) slot = _mgr->alloc_chain();
    slot->unpoison();
    // The chain is owned by a unique_ptr, so rehashing the map moves the unique_pointer, not the chain.
    rec.chain = slot.get();
  }
  return *rec.chain;
}

void TraceBuffer::begin(Device::ID initiator) {
  // Advance if the current slot's location buffer is full. Guarded on residency because a one-slot ring
  // current_node() is the same node before and after an advance; without it a full slot would advance twice.
  if (auto &head = current_node(); head.slot == _head && slot_full(head)) advance_slot();

  // Re-read the node: a watermark callback fired by advance_slot() may have acknowledged this very slot.
  auto &node = current_node();
  if (node.slot != NO_SLOT && node.slot != _head) throw RingOverflow(_head);

  // Allocate the location buffer now, so that commit() will not have to.
  if (node.locations == nullptr) node.locations = _mgr->alloc_buffer();

  // clear() keeps the capacity earned by previous programs.
  auto &rec = _recordings[initiator];
  assert(_open == nullptr && "begin() called while a recording is already open");

  rec.id = initiator;
  rec.prefix.clear();
  rec.body.clear();
  rec.postfix.clear();
  rec.active = true;
  rec.data_start = {};

  // By only allowing a single open recording, we eagerly claim the slot+entry after completing the other (throwing)
  // operations. Data chain lazily allocated.
  node.slot = _head;
  // Switched to a new slot, so we need to re-resolve the data chain if used.
  if (rec.slot != _head) rec.chain = nullptr;
  rec.slot = _head;
  rec.dp = {};

  // The ordinal is claimed but nothing is written to it.
  rec.ordinal = node.count++;
  node.open++;
  _open = &rec;
}

tvm::ProgramLocation TraceBuffer::commit(Device::ID initiator) {
  auto *rec = find_recording(initiator);
  assert(rec && "commit() called without a matching begin()");
  assert((rec == nullptr || rec->active) && "commit() called without a matching begin()");
  if (rec == nullptr || !rec->active) return {};

  // Release the reservation before anything that can throw.
  auto &node = node_at(rec->slot);
  assert(node.open > 0 && "commit() without a matching begin() reservation");
  node.open--;
  rec->active = false;
  _open = nullptr;

  const auto *stencil = resolve_body({rec->body.data(), rec->body.size()});
  auto ret = flush_to_ring(*rec, stencil);
  _footprint.programs++;

  // Advance once the slot is full and no recordings are open. Must be after flush_to_ring: advance_slot() runs
  // watermark callbacks, and a callback that acknowledges would reset this node while we're still writing to it.
  if (rec->slot == _head && slot_full(node) && node.open == 0) advance_slot();
  return ret;
}

void TraceBuffer::emit_prefix(Recording &rec, bits::span<const u8> encoded) {
  rec.prefix.insert(rec.prefix.end(), encoded.begin(), encoded.end());
}

void TraceBuffer::abort(Device::ID initiator) {
  auto *rec = find_recording(initiator);
  if (rec == nullptr || !rec->active) return;
  // Release the reservation, and revert the claimed ordinal. This executes inside Recorder::Instruction's destructor,
  // where a throw would std::terminate. We still throw because of asserts, but if you hit this assert, fix your buggy
  // program.
  auto &node = node_at(rec->slot);
  assert(node.open > 0 && "abort() without a matching begin() reservation");
  assert(rec->ordinal + 1 == node.count && "Can only abort most recent recording");
  node.open--;
  node.count--;
  // TODO: data chain may have "dead" data on it. With no concurrent recorders, we should be able to reclaim that data.
  rec->prefix.clear();
  rec->body.clear();
  rec->postfix.clear();
  rec->dp = {};
  rec->data_start = {};
  rec->chain = nullptr;
  rec->active = false;
  _open = nullptr;
}

void TraceBuffer::emit_body(Recording &rec, bits::span<const u8> encoded) {
  rec.body.insert(rec.body.end(), encoded.begin(), encoded.end());
}

void TraceBuffer::emit_postfix(Recording &rec, bits::span<const u8> encoded) {
  rec.postfix.insert(rec.postfix.end(), encoded.begin(), encoded.end());
}

DpAnchor TraceBuffer::dp_anchor(Recording &rec) const { return rec.dp; }

void TraceBuffer::set_dp_anchor(Recording &rec, pepp::bts::Buffer::Location at, u16 size, u16 stride) {
  rec.dp = DpAnchor{true, at, size, stride};
}

void TraceBuffer::emit_prefix(Device::ID initiator, bits::span<const u8> encoded) {
  auto rec = find_recording(initiator);
  assert(rec && "emit_prefix() outside a begin()/commit() pair");
  emit_prefix(*rec, encoded);
}

void TraceBuffer::emit_body(Device::ID initiator, bits::span<const u8> encoded) {
  auto rec = find_recording(initiator);
  assert(rec && "emit_body() outside a begin()/commit() pair");
  emit_body(*rec, encoded);
}

void TraceBuffer::emit_postfix(Device::ID initiator, bits::span<const u8> encoded) {
  auto rec = find_recording(initiator);
  assert(rec && "emit_postfix() outside a begin()/commit() pair");
  emit_postfix(*rec, encoded);
}

pepp::bts::Buffer::Location TraceBuffer::append_data(Device::ID initiator, bits::span<const u8> data) {
  auto *rec = find_recording(initiator);
  assert(rec && rec->active && "append_data() outside a begin()/commit() pair");
  if (rec == nullptr || !rec->active) return {};
  auto loc = data_chain(*rec).append(data);
  _footprint.data += data.size();
  if (rec->data_start.id == pepp::bts::Buffer::ID{0}) rec->data_start = loc;
  return loc;
}

DataSlot TraceBuffer::append_data_uninitialized(Recording &rec, std::size_t len) {
  const auto res = data_chain(rec).reserve(len);
  _footprint.data += len;
  // The first payload of a record is where the driver points DP before entering the program, so it is remembered
  // separately from the anchor, which keeps moving as further payloads are appended.
  if (rec.data_start.id == pepp::bts::Buffer::ID{0}) rec.data_start = res.loc;
  return DataSlot{res.loc, res.bytes};
}

DataSlot TraceBuffer::append_data_uninitialized(Device::ID initiator, std::size_t len) {
  auto rec = find_recording(initiator);
  assert(rec && "append_data_uninitialized() outside a begin()/commit() pair");
  return append_data_uninitialized(*rec, len);
}

bool TraceBuffer::is_recording(Device::ID initiator) const {
  return _open != nullptr && _open->id == initiator;
}

// --- Backpressure ---

void TraceBuffer::on_watermark(float threshold, WatermarkCallback cb) {
  _watermarks.push_back({threshold, std::move(cb), false});
}

void TraceBuffer::clear() {
  // Node::reset asserts open == 0, so we must close all open recordings.
  if (_open != nullptr) abort(_open->id);
  // Then we can return the underlying buffers (if any) to the buffer manager safely.
  for (auto &node : _ring) node.reset(*_mgr);
  for (auto &[initiator, rec] : _recordings) rec.chain = nullptr;
  _head = _tail = 0;

  // Reset all performance / footprint counters.
  _footprint = {};
  // All tables for stencil promotion must be cleared.
  _stencil_map.clear(), _pending_hashes.clear(), _stencil_locations.clear(), _stencils->clear();
  // Ensure there is a globally-available HALT opcode at a fixed location in memory. Not counted in _footprint.stencils.
  const auto halt = EncodedOp::Halt<0>{}.encode();
  _tombstone = {};
  _tombstone.code = _stencils->append({halt.data(), halt.size()});

  // The thresholds and callbacks are the UI's registrations and outlive any one run; only whether they have fired is
  // a property of the trace just discarded.
  for (auto &wm : _watermarks) wm.fired = false;
  // Deliberately untouched: _traced, _address_in_payload, _ring.size(), _mgr.
}

void TraceBuffer::acknowledge(Cursor up_to) {
  // Clamp to the head rather than trusting the caller. _tail running past _head would make ring_occupancy() evaluate
  // (_head - _tail) on unsigned values, underflow, and report an occupancy in the billions -- after which watermarks
  // fire arbitrarily and never reset. Worse, the loop below would reset() the node _head is still recording into,
  // returning its chains to the pool while an open Recording holds a pointer into them. A cursor held from before the
  // ring moved, or one taken from a different buffer, is an easy way to arrive here.
  const size_t limit = std::min(up_to.slot, _head);
  while (_tail < limit) {
    auto &node = node_at(_tail);
    // A recording that reserved an entry here has not closed yet, and is still appending to this node's chains.
    // reset() would hand those buffers back underneath it. Stop rather than skip: _tail has to stay contiguous, and
    // the caller can acknowledge the rest once the recording closes.
    if (node.open > 0) break;
    node.reset(*_mgr);
    _tail++;
  }
  // Reset watermarks that are now below the current occupancy.
  float occ = ring_occupancy();
  for (auto &wm : _watermarks) {
    if (occ < wm.threshold)
      wm.fired = false;
  }
}

float TraceBuffer::ring_occupancy() const {
  if (_ring.empty()) return 0.0f;
  return static_cast<float>(_head - _tail) / static_cast<float>(_ring.size());
}

// --- Footprint accounting ---

TraceBuffer::Footprint TraceBuffer::footprint() const { return _footprint; }

void TraceBuffer::reset_footprint() { _footprint = {}; }

std::size_t TraceBuffer::buffer_footprint() const {
  // Whole buffers, not bytes written -- this is the number that answers "how much memory is this actually holding",
  // which Footprint deliberately does not, since a half-empty buffer costs the same as a full one.
  std::size_t buffers = 0;
  for (auto &node : _ring) {
    if (node.locations) ++buffers;
    if (node.code) buffers += node.code->buffer_count();
    for (auto &[initiator, chain] : node.data)
      if (chain) buffers += chain->buffer_count();
  }
  if (_stencils) buffers += _stencils->buffer_count();
  return buffers * pepp::bts::Buffer::SIZE;
}

// --- Data chain navigation ---

// Both of these scan every slot's chains because replay has no notion of an initiator -- the machine holds a DP, not
// a Device::ID -- so there is nothing to narrow the search with. A buffer belongs to exactly one chain at a time, so
// the first hit is the right answer; the scan is bounded by the buffers of all data chains, which are a
// handful. Note this remains unscoped across slots, so a recycled Buffer::ID can still match a chain in a slot other
// than the one being replayed.
pepp::bts::Buffer::ID TraceBuffer::data_successor(pepp::bts::Buffer::ID id) const {
  for (auto &node : _ring) {
    for (auto &[initiator, chain] : node.data) {
      if (!chain) continue;
      auto succ = chain->successor(id);
      if (succ != pepp::bts::Buffer::ID{0}) return succ;
    }
  }
  return pepp::bts::Buffer::ID{0};
}

pepp::bts::Buffer::ID TraceBuffer::data_predecessor(pepp::bts::Buffer::ID id) const {
  for (auto &node : _ring) {
    for (auto &[initiator, chain] : node.data) {
      if (!chain) continue;
      auto pred = chain->predecessor(id);
      if (pred != pepp::bts::Buffer::ID{0}) return pred;
    }
  }
  return pepp::bts::Buffer::ID{0};
}

// --- Inspection ---

u32 TraceBuffer::hash(bits::span<const u8> data) { return static_cast<u32>(pepp::bts::fnv_1a(data)); }

u32 TraceBuffer::stencil_hits(u32 h) const {
  auto it = _stencil_map.find(h);
  return it != _stencil_map.end() ? it->second.hit_count : 0;
}

u16 TraceBuffer::stencil_size(u32 h) const {
  auto it = _stencil_map.find(h);
  return it != _stencil_map.end() ? static_cast<u16>(it->second.body.size()) : 0;
}

// --- Stencil dedup ---

bool TraceBuffer::stencil_matches(const StencilEntry &entry, bits::span<const u8> body) {
  return std::ranges::equal(entry.body, body);
}

const TraceBuffer::StencilEntry *TraceBuffer::resolve_body(bits::span<const u8> body) {
  // If the program is too short, the overhead of the call would be more than we save by promoting it.
  if (body.size() < PROMOTION_THRESHOLD) return nullptr;

  u32 hash = static_cast<u32>(pepp::bts::fnv_1a(body));

  // Already promoted? A hash match is not proof of a body match -- the hash is a truncated 32-bit FNV, so two distinct
  // bodies can collide. Substituting a CALL on a collision would replay someone else's memory writes in place of this
  // program's, which is silent and unrecoverable, so confirm the bytes before trusting the entry.
  if (auto it = _stencil_map.find(hash); it != _stencil_map.end() && stencil_matches(it->second, body)) {
    it->second.hit_count++;
    return &it->second;
  } else if (it != _stencil_map.end()) {
    // Collision: this body is not the promoted one. Inline it rather than calling the wrong stencil. It can never be
    // promoted itself, since the hash slot is taken, but correctness beats footprint here.
    return nullptr;
  }

  // Seen once before?
  if (_pending_hashes.contains(hash)) {
    // STCALL's operand has no room for another index.
    if (_stencil_locations.size() >= MAX_STENCILS) return nullptr;
    // Promote by copying body to stencil chain.
    // Must append RET to ensure that the caller has an opportunity to run its own postifx.
    // The RET is reached by falling out of the body, so the two must land in the same buffer.
    auto ret = EncodedOp::Ret<0>{}.encode();
    _stencils->ensure_capacity(body.size() + ret.size());
    // reserve() rather than append() to avoid walking data chain multiple times.
    const auto res = _stencils->reserve(body.size());
    bits::memcpy(res.bytes, body);
    _stencils->append({ret.data(), ret.size()});
    // The fixed cost of promotion is the unbounded lifetime of the stencil chain, which is amortized over re-uses.
    _footprint.stencils += body.size() + ret.size();

    StencilEntry entry{};
    entry.index = static_cast<u16>(_stencil_locations.size());
    entry.body = res.bytes;
    entry.hit_count = 2;
    _stencil_locations.push_back(res.loc);
    _pending_hashes.erase(hash);
    auto &promoted = _stencil_map[hash];
    promoted = entry;
    return &promoted;
  }

  // Maybe first occurrence? Cap the size of pending so that it doesn't grow unboundedly.
  if (_pending_hashes.size() >= MAX_PENDING_HASHES) _pending_hashes.clear();
  _pending_hashes.insert(hash);
  return nullptr;
}

tvm::ProgramLocation TraceBuffer::flush_to_ring(Recording &rec, const StencilEntry *stencil) {
  auto &node = node_at(rec.slot);

  // The subroutine is: [prefix][body or CALL][postfix][HALT]
  // There are no separators or terminators between these sections. Postfix holds only caller-injected instructions;
  // the HALT every location-buffer program must end with is written here rather than stored with them.
  // A promoted body is called by index. With no postfix, it is just [prefix][STCALLHALT], which returns to a HALT at
  // a fixed location in the TraceBuffer.
  using CallEncoding = decltype(EncodedOp::STCALL{}.encode());
  static_assert(std::is_same_v<CallEncoding, decltype(EncodedOp::STCALLHalt{}.encode())>);
  static constexpr std::size_t call_size = std::tuple_size_v<CallEncoding>;
  static constexpr auto halt = EncodedOp::Halt<0>{}.encode();
  const bool callhalt = stencil != nullptr && rec.postfix.empty();
  const std::size_t middle = stencil != nullptr ? call_size : rec.body.size();
  const std::size_t total = rec.prefix.size() + middle + rec.postfix.size() + (callhalt ? 0 : halt.size());

  // One reservation for the whole program, which also keeps it within a single buffer. Appending the three parts
  // separately generated multiple out-of-line copy operations.
  const auto reservation = node.code->reserve(total);
  u8 *out = reservation.bytes.data();
  // memcpy from an empty vector's data() may be passing null, which is undefined even for a zero length.
  if (!rec.prefix.empty()) std::memcpy(out, rec.prefix.data(), rec.prefix.size());
  out += rec.prefix.size();
  if (stencil != nullptr) {
    const CallEncoding call =
        callhalt ? EncodedOp::STCALLHalt{stencil->index}.encode() : EncodedOp::STCALL{stencil->index}.encode();
    std::memcpy(out, call.data(), call.size());
  } else if (!rec.body.empty()) std::memcpy(out, rec.body.data(), rec.body.size());
  out += middle;
  if (!rec.postfix.empty()) std::memcpy(out, rec.postfix.data(), rec.postfix.size());
  out += rec.postfix.size();
  if (!callhalt) std::memcpy(out, halt.data(), halt.size());
  const pepp::bts::Buffer::Location subroutine_start = reservation.loc;

  // The number of bytes actually written to the code chain vs the bytes.
  _footprint.code += total;
  // What if this body was inlined instead of promoted? Provides a metric for how much stencil promotion is saving us
  // rather than making promotion an optional feature.
  _footprint.code_if_inlined += rec.prefix.size() + rec.body.size() + rec.postfix.size() + halt.size();

  // Record where this program starts and where its data starts.
  const tvm::ProgramLocation program{subroutine_start, rec.data_start};
  emit_location(node, program);
  return program;
}

// --- Ring management ---

void TraceBuffer::advance_slot() {
  _head++;

  // Evaulate watermark callbacks
  float occ = ring_occupancy();
  for (auto &wm : _watermarks)
    if (!wm.fired && occ >= wm.threshold) wm.fired = true, wm.callback();

  // Overflow checking is handled by begin(ID).
}

// --- Location buffer I/O ---

namespace {
// Signed, because both code and data can jump randomly rather than being monotonically increasing.
i64 delta_of(pepp::bts::Buffer::Location from, pepp::bts::Buffer::Location to) {
  return (i64)to.as_u32() - (i64)from.as_u32();
}
} // namespace

u8 TraceBuffer::encode_location(bits::span<u8> out, tvm::ProgramLocation anchor, tvm::ProgramLocation value) {
  // Sized before anything is written, because a half-written entry is indistinguishable from a shorter one. Sizing is
  // a few comparisons, and an entry near the end of a group has less room left than a worst-case one needs.
  const i64 code = delta_of(anchor.code, value.code), data = delta_of(anchor.data, value.data);
  const unsigned size = bits::getSLEB128Size(code) + bits::getSLEB128Size(data);
  if (out.size() < size) throw std::out_of_range("encode_location: buffer is smaller than the entry it must hold");
  u8 *at = out.data();
  at += bits::encodeSLEB128(code, at);
  at += bits::encodeSLEB128(data, at);
  return (u8)size;
}

tvm::ProgramLocation TraceBuffer::decode_location(bits::span<const u8> in, tvm::ProgramLocation anchor, u8 &size) {
  using Location = pepp::bts::Buffer::Location;
  size = 0;
  const u8 *at = in.data(), *end = in.data() + in.size();
  const char *error = nullptr;
  unsigned code_bytes = 0, data_bytes = 0;
  const i64 code = bits::decodeSLEB128(at, &code_bytes, end, &error);
  if (error != nullptr) return {};
  const i64 data = bits::decodeSLEB128(at + code_bytes, &data_bytes, end, &error);
  if (error != nullptr) return {};
  size = (u8)(code_bytes + data_bytes);
  // A corrupt delta wraps rather than saturating, which mirrors how the encoder measured it.
  const auto dest_code = Location::from_u32((u32)((i64)anchor.code.as_u32() + code));
  const auto dest_data = Location::from_u32((u32)((i64)anchor.data.as_u32() + data));
  return tvm::ProgramLocation{dest_code, dest_data};
}

u16 TraceBuffer::group_of(const Node &node, u16 ordinal) {
  // Find the last group which starts with an ordinal less than this one (e.g., greatest lower bound).
  if (node.groups == 0) throw std::out_of_range("group_of() called on a slot with no groups");
  const auto first = node.group_first_ordinal.begin();
  const auto at = std::upper_bound(first, first + node.groups, ordinal);
  return (u16)((at - first) - 1);
}

std::size_t TraceBuffer::room_left(const Node &node) {
  const std::size_t whole = (LOCATION_GROUPS - node.groups) * (std::size_t)LOCATION_GROUP_STRIDE;
  const std::size_t partial = node.groups == 0 ? 0 : LOCATION_GROUP_STRIDE - node.group_used[node.groups - 1];
  return whole + partial;
}

bool TraceBuffer::slot_full(const Node &node) const {
  if (node.count >= MAX_LOCATION_ENTRIES) return true;
  // Unwritten ordinal could encode to a full 2*5B delta. +1 because you usually call this as you're wanting to emit the
  // next location.
  else return room_left(node) < (node.open + 1) * MAX_LOCATION_ENTRY_BYTES;
}

u8 *TraceBuffer::group_base(Node &node, u16 group) {
  return node.locations->data() + (std::size_t)group * LOCATION_GROUP_STRIDE;
}

void TraceBuffer::emit_location(Node &node, tvm::ProgramLocation program) {
  assert(node.locations != nullptr && "emit_location() in a slot with no location buffer");
  const u8 delta_size = (u8)(bits::getSLEB128Size(delta_of(node.last_emitted.code, program.code)) +
                             bits::getSLEB128Size(delta_of(node.last_emitted.data, program.data)));
  // If this would be this slot's first ProgramLocation or if this delta overflows the current group, start a new group.
  if (node.groups == 0 || node.group_used[node.groups - 1] + delta_size > LOCATION_GROUP_STRIDE) {
    if (node.groups == LOCATION_GROUPS) throw RingOverflow(node.slot);
    const u16 group = node.groups++;
    node.group_first_ordinal[group] = (u16)(node.count - 1);
    std::memcpy(group_base(node, group), &program, sizeof(program));
    node.group_used[group] = sizeof(program);
    _footprint.location_bytes += sizeof(program);
    // An extra u16 in both group_first_ordinal and group_used
    _footprint.location_aux_bytes += 2 * sizeof(u16);
    const std::size_t used = (std::size_t)(group + 1) * LOCATION_GROUP_STRIDE;
    if (node.locations->used_capacity() < used)
      node.locations->allocate_uninitialized(used - node.locations->used_capacity());
  } else {
    const u16 group = (u16)(node.groups - 1);
    u8 *at = group_base(node, group) + node.group_used[group];
    const std::size_t room = LOCATION_GROUP_STRIDE - node.group_used[group];
    const u8 wrote = encode_location({at, room}, node.last_emitted, program);
    if (wrote != delta_size) throw std::out_of_range("getSLEB128Size disagreed with decodeSLEB128");
    node.group_used[group] = (u16)(node.group_used[group] + delta_size);
    _footprint.location_bytes += delta_size;
  }
  node.last_emitted = program;
}

tvm::ProgramLocation TraceBuffer::read_location(const Node &node, u16 ordinal) const {
  // A slot that was never written or reclaimed by acknowledge() has no buffer.
  if (node.locations == nullptr || ordinal >= node.count) return {};
  // This recording is open. Return a program which immediately halts rather than returning a partially-written program.
  else if (ordinal >= node.count - node.open) return _tombstone;

  const u16 group = group_of(node, ordinal);
  const u8 *base = node.locations->data() + (std::size_t)group * LOCATION_GROUP_STRIDE;
  // Copy the anchor out of the buffer, then scan forward to the requested ordinal.
  tvm::ProgramLocation program{};
  std::memcpy(&program, base, sizeof(program));
  u16 offset = sizeof(program);
  for (u16 i = node.group_first_ordinal[group]; i < ordinal; ++i) {
    u8 size = 0;
    program = decode_location({base + offset, (std::size_t)(node.group_used[group] - offset)}, program, size);
    if (size == 0) return {}; // SLEB-encoded offset was corrupt. Return a null program.
    offset += size;
  }
  return program;
}

// --- Cursor / Iteration ---

Cursor TraceBuffer::cursor() const { return {_head, current_node().count}; }

Cursor TraceBuffer::committed_cursor() const {
  if (_open == nullptr) return cursor();
  return Cursor{_open->slot, _open->ordinal};
}

TraceBuffer::CursorRange TraceBuffer::range(Cursor from, Cursor to) const {
  CursorRange r;
  r._begin = Iterator(this, from);
  r._end = Iterator(this, to);
  return r;
}

// --- Iterator ---

TraceBuffer::Iterator::Iterator(const TraceBuffer *tb, Cursor cursor) : _tb(tb), _cursor(cursor) {}

TraceBuffer::Iterator::reference TraceBuffer::Iterator::operator*() const {
  // If not resident, returns nullptr rather than returning a pointer to an overwritten location.
  const Node *node = _tb->resident_node(_cursor.slot);
  if (node == nullptr) return {};
  return _tb->read_location(*node, _cursor.ordinal);
}

TraceBuffer::Iterator &TraceBuffer::Iterator::operator++() {
  _cursor.ordinal++;
  // A slot that is no longer resident reports no entries, so iteration goes to the next one.
  const u16 count = _tb->count_at(_cursor.slot);
  // Advance to the next slot only if we've exhausted this one AND we're
  // behind _head. At the head slot, entry == count is the past-the-end
  // sentinel that cursor() returns — don't normalize past it.
  if (_cursor.ordinal >= count && _cursor.slot < _tb->_head) {
    _cursor.slot++;
    _cursor.ordinal = 0;
  }
  return *this;
}

TraceBuffer::Iterator TraceBuffer::Iterator::operator++(int) {
  auto tmp = *this;
  ++(*this);
  return tmp;
}

TraceBuffer::Iterator &TraceBuffer::Iterator::operator--() {
  if (_cursor.ordinal > 0) {
    _cursor.ordinal--;
    return *this;
  }
  // Step back into the previous slot's last entry.
  // Both gaurds ensure that you don't hit UB in release, with assert for debug where I ought to fix my code.
  assert(_cursor.slot > 0 && "decrement past beginning");
  if (_cursor.slot == 0) return *this;
  const u16 count = _tb->count_at(_cursor.slot - 1);
  assert(count > 0 && "decrement into a slot that is empty or no longer resident");
  if (count == 0) return *this; // Don't over-decrement, else loop might run infinitely.
  _cursor.slot--;
  _cursor.ordinal = count - 1;
  return *this;
}

TraceBuffer::Iterator TraceBuffer::Iterator::operator--(int) {
  auto tmp = *this;
  --(*this);
  return tmp;
}

bool TraceBuffer::Iterator::operator==(const Iterator &other) const { return _cursor == other._cursor; }

} // namespace tvm

std::string tvm::TraceBuffer::describe(std::string_view label, const Footprint &f) const {
  return fmt::format("{}: {:.1f} B/instr over {} instrs (inlined: {:.1f}) | ratio {:.3f} | code {} stencils {} data {} "
                     "locations {} | {} stencils promoted, {} hashes pending | {} KiB reserved",
                     label, f.bytes_per_program(), f.programs, f.bytes_per_program_if_inlined(), f.compression_ratio(),
                     f.code, f.stencils, f.data, f.locations(), stencil_count(), pending_count(),
                     buffer_footprint() / 1024);
}
