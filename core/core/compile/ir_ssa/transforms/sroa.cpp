/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "core/compile/ir_ssa/transforms/sroa.hpp"
#include <algorithm>
#include <optional>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/stack_lifetime.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/math/geom/interval.hpp"

namespace pepp::tc::ssa {
namespace {

using ByteRange = pepp::core::Interval<i64>;

// Returns the closed interval of the bytes starting at an offset.
ByteRange byte_range(i64 offset, i64 size) { return {offset, offset + size - 1}; }

i64 length_of(const ByteRange &range) { return range.upper() - range.lower() + 1; }

// A byte range of a candidate given its own slot, either a field or a gap.
struct Partition {
  ByteRange bytes;
  // The type of the first load or store of these bytes, in this local or one joined to it by a blit. A gap has no type.
  DataType type{};
  // True if a store or blit writes the field.
  bool stored = false;
  // The address of the slot.
  Ref slot{};
};

// Returns true for a gap.
bool is_gap(const Partition &partition) { return !partition.type.bits; }

// A local considered for splitting.
struct Candidate {
  Ins alloc;
  // In bytes.
  i64 size = 0;
  // The fields, and after create_slots() also the gaps.
  std::vector<Partition> partitions{};
  // Set by a blit, or by a load or store through a computed address. promote rejects both.
  bool needs_rewrite = false;
  // True if the pass must not split the local.
  bool whole = false;
  // The allocs replacing the local's alloc.
  std::vector<Ins> allocs{};
};

// An address operand of a load, store or blit.
struct AddressOperand {
  Ref address;
  // Null for plain memory, i.e., memory outside every candidate.
  Candidate *candidate = nullptr;
  // In bytes from the start of the candidate.
  i64 offset = 0;
};

struct Candidates {
  const BaseOffsets &offsets;
  // In the order of their allocs.
  std::vector<Candidate> list{};
  // Indexed by TmpID. For the result of a candidate's alloc, the index of the candidate. Otherwise nullopt.
  std::vector<std::optional<u32>> indices;

  // Returns the operand, with its candidate if the address is based on one.
  AddressOperand find(Ref address) {
    const auto resolved = offsets.resolve(address);
    if (!resolved) return {address};
    const auto index = indices[base_tmp(*resolved).value];
    if (!index) return {address};
    return {address, &list[*index], resolved->offset};
  }

  // Like find(), but treats a candidate kept whole as plain memory.
  AddressOperand find_split(Ref address) {
    const AddressOperand ret = find(address);
    return ret.candidate && ret.candidate->whole ? AddressOperand{address} : ret;
  }
};

struct Blit {
  AddressOperand source;
  AddressOperand destination;
  // In bytes.
  i64 size = 0;
};

// Returns as candidates the start block's allocs with a constant size, no escaping address and no volatile access.
Candidates find_candidates(const Function &fn, const BaseOffsets &offsets, const AliasAnalysis &aliases) {
  const std::vector<bool> volatile_bases = find_volatile_bases(fn, offsets);
  Candidates ret{.offsets = offsets, .indices = std::vector<std::optional<u32>>(fn.tmps.size())};
  for (const Ins &ins : fn.start()->ins) {
    if (ins.op.op != Op::Alloc) continue;
    const TmpID alloc = ins.to.tmp_id();
    const auto size = integer_constant(fn, ins.args[0]);
    if (!size || aliases.escapes({alloc, 0}) || volatile_bases[alloc.value]) continue;
    ret.indices[alloc.value] = static_cast<u32>(ret.list.size());
    ret.list.push_back({.alloc = ins, .size = *size});
  }
  return ret;
}

// Returns the operand for a number of bytes at an address. If they extend past either end of their candidate, keeps it
// whole and returns plain memory.
AddressOperand in_bounds_operand(Candidates &candidates, Ref address, i64 size) {
  const AddressOperand ret = candidates.find(address);
  if (!ret.candidate || (ret.offset >= 0 && ret.offset <= ret.candidate->size - size)) return ret;
  ret.candidate->whole = true;
  return {address};
}

// Returns the field spanning exactly the byte range. If there is none, adds it with the type.
Partition &find_or_add_field(Candidate &candidate, const ByteRange &bytes, DataType type) {
  const auto found = std::ranges::find(candidate.partitions, bytes, &Partition::bytes);
  if (found != candidate.partitions.end()) return *found;
  return candidate.partitions.emplace_back(Partition{.bytes = bytes, .type = type});
}

// Returns the data type of the bytes accessed by a load or store.
DataType access_type(const Ins &ins) {
  if (ins.op.op == Op::Store) return ins.op.type();
  else if (is_extending(ins)) return {Encoding::Bits, ins.op.type().bits};
  return data_type_of(ins.cls);
}

// Adds the field accessed by a load or store. A store also marks the field stored.
void add_access(Candidates &candidates, const Ins &ins) {
  const bool is_store = ins.op.op == Op::Store;
  const MemoryAccess access = (is_store ? write_access(ins) : read_access(ins)).value();
  const AddressOperand at = in_bounds_operand(candidates, access.address, access.size);
  if (!at.candidate) return;
  at.candidate->needs_rewrite |= access.address != at.candidate->alloc.to;
  const ByteRange bytes = byte_range(at.offset, access.size);
  find_or_add_field(*at.candidate, bytes, access_type(ins)).stored |= is_store;
}

// Adds the field of each load and store, keeps whole each candidate passed or returned by value, and returns the blits.
std::vector<Blit> collect_fields(const Function &fn, Candidates &candidates) {
  std::vector<Blit> ret;
  const auto keep_whole = [&](Ref address) {
    if (Candidate *candidate = candidates.find(address).candidate) candidate->whole = true;
  };
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins) {
      if (ins.op.op == Op::Load || ins.op.op == Op::Store) add_access(candidates, ins);
      else if (ins.op.op == Op::Blit) {
        const i64 size = ins.op.size();
        const Blit blit{in_bounds_operand(candidates, ins.args[0], size),
                        in_bounds_operand(candidates, ins.args[1], size), size};
        for (const AddressOperand &operand : {blit.source, blit.destination})
          if (operand.candidate) operand.candidate->needs_rewrite = true;
        ret.push_back(blit);
      } else if (ins.op.op == Op::Call) {
        const CallSite &call = fn.calls[ins.args[1].index];
        for (std::size_t i = 0; i < call.args.size(); ++i)
          if (call.signature.params[i].purpose == ArgumentPurpose::StructArgument) keep_whole(call.args[i]);
      }
    }
    if (block->jump.op == JumpOp::Ret && fn.signature.result.aggregate) keep_whole(block->jump.arg);
  }
  return ret;
}

// Copies the fields inside one operand's blitted bytes to the other's candidate. Returns true if it added a field.
bool carry_range(const AddressOperand &from, const AddressOperand &to, i64 size) {
  const ByteRange range = byte_range(from.offset, size);
  const std::size_t count = to.candidate->partitions.size();
  // Both operands may share a candidate, and appending then invalidates references, so index and copy each field.
  for (std::size_t i = 0; i < from.candidate->partitions.size(); ++i) {
    const Partition field = from.candidate->partitions[i];
    if (!pepp::core::contains(range, field.bytes)) continue;
    const i64 offset = field.bytes.lower() - from.offset + to.offset;
    find_or_add_field(*to.candidate, byte_range(offset, length_of(field.bytes)), field.type);
  }
  return to.candidate->partitions.size() != count;
}

// Carries fields between each blit's two candidates until neither gains one.
void carry_fields(const std::vector<Blit> &blits) {
  bool changed = false;
  do {
    changed = false;
    for (const auto &[source, destination, size] : blits)
      if (source.candidate && !source.candidate->whole && destination.candidate && !destination.candidate->whole) {
        changed |= carry_range(source, destination, size);
        changed |= carry_range(destination, source, size);
      }
  } while (changed);
}

// Sorts each candidate's fields by offset. Keeps whole each candidate with no field, two overlapping fields, a field
// crossing an end of a blit, or only loads and stores of its own address.
void reject_conflicts(Candidates &candidates, const std::vector<Blit> &blits) {
  for (Candidate &candidate : candidates.list) {
    std::ranges::sort(candidate.partitions, {}, &Partition::bytes);
    const auto overlapping =
        std::ranges::adjacent_find(candidate.partitions, [](const Partition &left, const Partition &right) {
          return pepp::core::intersects(left.bytes, right.bytes);
        });
    if (candidate.partitions.empty() || overlapping != candidate.partitions.end() || !candidate.needs_rewrite)
      candidate.whole = true;
  }
  for (const Blit &blit : blits)
    for (const AddressOperand *operand : {&blit.source, &blit.destination}) {
      if (!operand->candidate) continue;
      const ByteRange range = byte_range(operand->offset, blit.size);
      const auto crosses = [&](const Partition &field) {
        return pepp::core::intersects(range, field.bytes) && !pepp::core::contains(range, field.bytes);
      };
      if (std::ranges::any_of(operand->candidate->partitions, crosses)) operand->candidate->whole = true;
    }
}

// Marks each field written by a blit as stored, since rewrite() turns a load of a field never stored into undef.
void mark_blit_stores(const std::vector<Blit> &blits) {
  for (const Blit &blit : blits)
    if (Candidate *candidate = blit.destination.candidate)
      for (Partition &field : candidate->partitions)
        if (pepp::core::contains(byte_range(blit.destination.offset, blit.size), field.bytes)) field.stored = true;
}

// Adds a gap for each maximal run of bytes outside the fields, and gives each field and gap a slot with an unplaced
// alloc. Callers must pass disjoint fields sorted by offset.
void create_slots(Builder &builder, ValueClass pointer, bts::StringID name, Candidate &candidate) {
  std::vector<Partition> partitions;
  i64 end = 0;
  for (const Partition &field : candidate.partitions) {
    if (field.bytes.lower() > end) partitions.push_back({.bytes = byte_range(end, field.bytes.lower() - end)});
    partitions.push_back(field);
    end = field.bytes.upper() + 1;
  }
  if (end < candidate.size) partitions.push_back({.bytes = byte_range(end, candidate.size - end)});
  for (Partition &partition : partitions) {
    const u32 size = static_cast<u32>(length_of(partition.bytes));
    // A blit copies bytes, so a gap needs no alignment.
    const u32 alignment = is_gap(partition) ? 1 : std::min(candidate.alloc.op.alignment(), size);
    Ins alloc = builder.new_alloc(pointer, size, alignment, name);
    alloc.set_location(candidate.alloc.location());
    partition.slot = alloc.to;
    candidate.allocs.push_back(alloc);
  }
  candidate.partitions = std::move(partitions);
}

// Returns the field or gap holding a byte. Callers must pass an offset inside a split candidate.
const Partition &partition_at(const Candidate &candidate, i64 offset) {
  return *std::ranges::find_if(
      candidate.partitions, [&](const Partition &partition) { return pepp::core::contains(partition.bytes, offset); });
}

// Returns the address of the byte a number of bytes past an operand. For a split candidate, the address lies in the
// slot of that byte. Places an add for a nonzero offset.
Ref address_at(Builder &builder, ValueClass pointer, const AddressOperand &operand, i64 distance) {
  Ref base = operand.address;
  if (operand.candidate) {
    const Partition &partition = partition_at(*operand.candidate, operand.offset + distance);
    base = partition.slot;
    distance += operand.offset - partition.bytes.lower();
  }
  if (distance == 0) return base;
  return builder.place(Operation{Op::Add}, pointer, {base, builder.get_con(Con{distance})});
}

// Returns the value of a field of the source: undef if nothing writes the field, otherwise a load of the type.
Ref load_field(Builder &builder, const c::DataLayout &layout, const AddressOperand &source, i64 distance,
               DataType type) {
  const ValueClass cls = promoted_class(type, layout).value();
  if (source.candidate && !partition_at(*source.candidate, source.offset + distance).stored)
    return builder.place(Operation{Op::Copy}, cls, {undef});
  const Operation load =
      type.bits < 8 * size_of(cls) ? Operation{Op::Load, DataType{Encoding::Unsigned, type.bits}} : Operation{Op::Load};
  const ValueClass pointer = pointer_class(layout).value();
  return builder.place(load, cls, {address_at(builder, pointer, source, distance)});
}

// Replaces a blit by a load and a store for each field inside it, and a smaller blit for each gap. Callers must pass at
// least one split operand.
void split_blit(Builder &builder, const c::DataLayout &layout, const AddressOperand &source,
                const AddressOperand &destination, i64 size) {
  const ValueClass pointer = pointer_class(layout).value();
  // Two split candidates have the same fields inside the blit, so divide the blit by either one's.
  const AddressOperand &split = source.candidate ? source : destination;
  i64 done = 0;
  while (done < size) {
    const Partition &partition = partition_at(*split.candidate, split.offset + done);
    const i64 length = std::min(partition.bytes.upper() + 1 - (split.offset + done), size - done);
    if (is_gap(partition)) {
      const Ref from = address_at(builder, pointer, source, done);
      const Ref to = address_at(builder, pointer, destination, done);
      builder.place_blit(static_cast<u32>(length), from, to);
    } else {
      // promote rejects a slot with stores of different classes, so take the type of the written field.
      const DataType type =
          destination.candidate ? partition_at(*destination.candidate, destination.offset + done).type : partition.type;
      const Ref value = load_field(builder, layout, source, done, type);
      const Ref to = address_at(builder, pointer, destination, done);
      builder.place(Ins{{Op::Store, type}, ValueClass::I16, {}, {value, to}});
    }
    done += length;
  }
}

// Moves a load or store to its field's slot, and turns a load of a field never stored into undef. Overwrites with a nop
// each computation of a split candidate's address, and the candidate's alloc after placing the new allocs.
void rewrite_ins(Builder &builder, Candidates &candidates, Ins &ins) {
  if (ins.op.op == Op::Load || ins.op.op == Op::Store) {
    const std::size_t operand = ins.op.op == Op::Store ? 1 : 0;
    const AddressOperand at = candidates.find_split(ins.args[operand]);
    if (!at.candidate) return;
    const Partition &field = partition_at(*at.candidate, at.offset);
    ins.args[operand] = field.slot;
    if (ins.op.op == Op::Load && !field.stored) {
      ins.op = Op::Copy;
      ins.args = {undef, Ref{}};
    }
  } else if (ins.to) {
    const Candidate *candidate = candidates.find_split(ins.to).candidate;
    if (!candidate) return;
    else if (ins.to == candidate->alloc.to)
      for (const Ins &alloc : candidate->allocs) builder.place(alloc);
    ins = nop;
  }
}

// Rewrites the instructions using split candidates, and returns the number of blits replaced.
u32 rewrite(Builder &builder, Function &fn, const c::DataLayout &layout, Candidates &candidates) {
  u32 ret = 0;
  for (Block *block : fn.blocks) {
    const std::vector<Ins> old = std::move(block->ins);
    block->ins.clear();
    builder.switch_to_block(block);
    for (Ins ins : old) {
      // Instructions placed for this one take its location.
      builder.set_current_location(fn.locations[ins.location().value]);
      AddressOperand source, destination;
      if (ins.op.op == Op::Blit) {
        source = candidates.find_split(ins.args[0]);
        destination = candidates.find_split(ins.args[1]);
      }
      if (source.candidate || destination.candidate) {
        split_blit(builder, layout, source, destination, ins.op.size());
        ++ret;
      } else {
        rewrite_ins(builder, candidates, ins);
        builder.place(ins);
      }
    }
  }
  return ret;
}

} // namespace

void sroa(Function &fn, const Module &module, PassContext &context) {
  const auto &layout = module.layout;
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  Candidates candidates = find_candidates(fn, offsets, aliases);
  const std::vector<Blit> blits = collect_fields(fn, candidates);
  carry_fields(blits);
  reject_conflicts(candidates, blits);
  mark_blit_stores(blits);

  Builder builder(fn);
  const ValueClass pointer = pointer_class(layout).value();
  u32 slots_split = 0;
  for (Candidate &candidate : candidates.list) {
    if (candidate.whole) continue;
    create_slots(builder, pointer, fn.tmps[candidate.alloc.to.index].name, candidate);
    ++slots_split;
  }
  const u32 blits_split = rewrite(builder, fn, layout, candidates);
  context.count(fn, SroaCounter::SlotsSplit, slots_split);
  context.count(fn, SroaCounter::BlitsSplit, blits_split);
}

} // namespace pepp::tc::ssa
