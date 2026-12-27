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

#include "core/compile/backend/pep10/instruction_selector.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

using namespace detail;

namespace {
// The Pep/10 instruction rows, indexed by behavior and then target register, with RegisterID{} for no target.
constexpr auto instruction_rows = []() consteval {
  std::array<std::array<const pep::InstructionDefinition *, register_count + 1>, std::to_underlying(MAX_VALUE)> ret{};
  for (const pep::InstructionDefinition &row : pep::pep10::instructions) {
    ralloc::RegisterID reg;
    if (row.target == pep::Register::A) reg = register_a;
    else if (row.target == pep::Register::X) reg = register_x;
    else if (row.target != pep::Register::INVALID)
      throw std::logic_error("InstructionSelector: a row has a target other than A or X");
    const pep::InstructionDefinition *&entry = ret[std::to_underlying(row.behavior)][reg.value];
    if (entry) throw std::logic_error("InstructionSelector: two rows have the same behavior and target");
    entry = &row;
  }
  return ret;
}();

bool is_all_ones(const ssa::Function &fn, ssa::Ref ref) {
  const auto integer = ssa::integer_constant(fn, ref);
  return integer && (*integer & bits::mask(word_bytes)) == bits::mask(word_bytes);
}

u8 access_bytes(const ssa::Ins &ins) {
  const u32 bytes = ssa::load_store_size(ins);
  if (bytes > word_bytes) unsupported(fmt::format("a {} of {} bytes", ssa::op_info(ins.op.op).name, bytes));
  return bytes;
}

// Returns true for a value in d or s mode, where with_offset() reaches each byte.
bool is_word_in_memory(const ValueLocation &location) {
  return location.mode == pep::AddrMode::D || (location.mode == pep::AddrMode::S && !location.is_slot_address);
}
} // namespace

InstructionSelector::InstructionSelector(const FunctionLoweringInfo &info, const FrameLayout &frame,
                                         std::span<core::symbol::Entry *const> labels,
                                         Streamer<PepInstruction> &streamer)
    : _info(info), _frame(frame), _labels(labels), _streamer(streamer), _block_labels(info.fn.blocks.size()),
      _next_blocks(info.fn.blocks.size()) {
  // The verifier rejects a jump to the start block, so only later blocks need a label.
  for (std::size_t i = 1; i < _block_labels.size(); ++i) _block_labels[i] = _streamer.context().local_symbol();
  for (std::size_t i = 1; i < info.block_order.size(); ++i)
    _next_blocks[info.block_order[i - 1]->id] = info.block_order[i];
}

void InstructionSelector::select_function(std::span<const ralloc::RegisterID> registers) {
  _registers = registers;
  const ssa::Function &fn = _info.fn;

  if (fn.section.name) unsupported("a function in a non-default section");
  place_label(_streamer, _info.module.names.text(fn.name), fn.linkage);

  place_prologue();
  for (const ssa::Block *block : _info.block_order) {
    if (core::symbol::Entry *label = _block_labels[block->id]) _streamer.append_label(label);
    for (u32 i = 0; i <= block->ins.size(); ++i) select(ssa::ProgramPoint{block, i});
  }
}

u32 InstructionSelector::size_in_bytes(ssa::ProgramPoint point, std::span<const ralloc::RegisterID> registers) {
  return trial_size_in_bytes(registers, [&] { select(point); });
}

u32 InstructionSelector::prologue_size_in_bytes(std::span<const ralloc::RegisterID> registers) {
  return trial_size_in_bytes(registers, [&] { place_prologue(); });
}

u32 InstructionSelector::trial_size_in_bytes(std::span<const ralloc::RegisterID> registers,
                                             const std::function<void()> &place_code) {
  _registers = registers;
  const AsmbContext &ctx = _streamer.context();
  StreamerBase::Checkpoint trial(_streamer);
  const std::size_t first = ctx.lines().size(), first_label = _next_local_label;
  place_code();
  u32 ret = 0;
  // A label line has no size.
  for (const MachineIR *line : ctx.lines().subspan(first)) ret += static_cast<u32>(line->object_size(0).value_or(0));
  trial.rollback();
  _next_local_label = first_label;
  return ret;
}

void InstructionSelector::place_prologue() {
  // A trial may have ended at a volatile access.
  _is_volatile = false;
  if (_frame.size != 0) place(SUBSP, pep::AddrMode::I, word_immediate(_frame.size));
  const ArgumentLocations locations = locate_arguments(_info.fn.signature, _info.module);
  // Move the parameters in order, since loading a later one may overwrite A, where the first argument arrives.
  for (std::size_t i = 0; i < locations.arguments.size(); ++i) {
    const ssa::TmpID param = _info.fn.start()->params.at(i);
    // A byval parameter needs no move, since we recompute its address at each use.
    if (_info.base_offsets.find(param)) continue;
    const ralloc::RegisterID argument_reg = locations.arguments[i].reg, param_reg = _registers[param.value];
    if (argument_reg && param_reg) copy_register(argument_reg, param_reg);
    else if (argument_reg && is_read(param)) store_to_slot(argument_reg, param);
    // A stack argument is already in its slot, so only a parameter with a register needs a load.
    else if (param_reg) place(LDW, param_reg, slot_location(param));
  }
}

void InstructionSelector::select(ssa::ProgramPoint point) {
  _is_volatile = point.ins() && ssa::is_volatile(point.ins()->op);
  if (!point.ins()) return select(point.block->jump, point);
  const ssa::Ins &ins = *point.ins();
  switch (ins.op.op) {
  // The frame layout already reserves an Alloc's memory.
  case ssa::Op::Alloc: [[fallthrough]];
  case ssa::Op::Nop: return;
  // Select these three first, since the checks below skip an instruction whose result nothing reads.
  case ssa::Op::Store: return select_store(ins, point);
  case ssa::Op::Blit: return select_blit(ins, point);
  case ssa::Op::Call: return select_call(ins, point);
  case ssa::Op::Load: [[fallthrough]];
  case ssa::Op::Add: [[fallthrough]];
  case ssa::Op::Sub: [[fallthrough]];
  case ssa::Op::Neg: [[fallthrough]];
  case ssa::Op::And: [[fallthrough]];
  case ssa::Op::Or: [[fallthrough]];
  case ssa::Op::Xor: [[fallthrough]];
  case ssa::Op::Cmp: [[fallthrough]];
  case ssa::Op::Ext: [[fallthrough]];
  case ssa::Op::Trunc: [[fallthrough]];
  case ssa::Op::Shl: [[fallthrough]];
  case ssa::Op::Shr: [[fallthrough]];
  case ssa::Op::Sar: [[fallthrough]];
  case ssa::Op::Copy: break;
  default: unsupported(fmt::format("the operation {}", ssa::op_info(ins.op.op).name));
  }
  const bool wider_than_word = ssa::size_of(ins.cls) > word_bytes;
  const bool is_move = ins.op.op == ssa::Op::Copy || ins.op.op == ssa::Op::Load;
  const bool is_shift = ins.op.op == ssa::Op::Shl || ins.op.op == ssa::Op::Shr || ins.op.op == ssa::Op::Sar;
  // Select moves of every class. Select arithmetic, logic, conversions and shifts only on integers.
  if (wider_than_word && !is_move && (!ssa::is_wide(ins.cls) || ins.op.op == ssa::Op::Cmp))
    unsupported(fmt::format("the operation {} on the class {}", ssa::op_info(ins.op.op).name, ssa::to_string(ins.cls)));

  const ssa::TmpID to = ins.to.tmp_id();
  // Place nothing for a known value, since we recompute it at each use.
  if (_info.base_offsets.find(to)) return;
  // A volatile load must access memory even if nothing reads its result.
  else if (!is_read(to) && !_is_volatile) return;
  // Place nothing for a load if every use can read its source.
  else if (equivalent_memory_location(to)) return;
  else if (ins.op.op == ssa::Op::Load && ssa::load_store_size(ins) > word_bytes) select_wide_access(ins, point);
  else if (ins.op.op == ssa::Op::Load) select_load(ins, point);
  else if (ins.op.op == ssa::Op::Cmp) select_cmp(ins, point);
  else if (ins.op.op == ssa::Op::Ext) select_ext(ins, point);
  else if (ins.op.op == ssa::Op::Trunc) select_wide_copy(ins, point);
  else if (is_shift) select_shift(ins, point);
  else if (!is_move && wider_than_word) select_wide_arithmetic(ins, point);
  // Copy only the index, since each load or store through the pointer adds the rest.
  else if (const ssa::IndexedAddress *indexed = find_indexed_address(to))
    copy(ssa::Ref::tmp(indexed->index), to, point);
  else if (!is_move) select_arithmetic(ins, point);
  // Place nothing for a copy within one slot, or for a copy of undef, since any value will do.
  else if (ins.args[0] == ssa::undef || shares_slot(ins.args[0], to)) return;
  else if (wider_than_word) select_wide_copy(ins, point);
  else copy(ins.args[0], to, point);
}

void InstructionSelector::select_arithmetic(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const ssa::TmpID to = ins.to.tmp_id();
  ssa::Ref left = ins.args[0], right = ins.args[1];
  const bool is_xor = ins.op.op == ssa::Op::Xor;
  if (is_xor && is_all_ones(_info.fn, left)) std::swap(left, right);
  // NOT is unary, so drop the all-ones operand of the xor.
  const bool is_complement = is_xor && is_all_ones(_info.fn, right);
  if (is_complement) right = {};

  const ScratchRegister work = work_register(ins, point);

  // Swap the operands if the right one is a slot address, which no instruction reads, or is in the work register, which
  // loading the left one overwrites. Keep the order if the left one is a slot address. A swapped sub computes a - b as
  // -b + a.
  bool negate = false;
  if (right && !location_of(left).is_slot_address &&
      (location_of(right).is_slot_address || location_of(right).reg == work.reg)) {
    std::swap(left, right);
    negate = ins.op.op == ssa::Op::Sub;
  }
  const ValueLocation right_location = right ? location_of(right) : ValueLocation{};
  // A right slot address implies a left one, so computing it in the work register overwrites neither.
  if (right_location.is_slot_address) load(right, work.reg);
  // No instruction reads two registers, so push a right operand held in one. Both operands may be the same temporary,
  // so push before negating.
  const ralloc::RegisterID right_reg = right_location.is_slot_address ? work.reg : right_location.reg;
  if (right_reg) push(right_reg);
  load(left, work.reg);
  if (negate) place(NEG, work.reg);

  if (is_complement) place(NOT, work.reg);
  else if (!right) place(NEG, work.reg);
  else
    place(arithmetic_behavior(negate ? ssa::Op::Add : ins.op.op), work.reg,
          right_reg ? stack_location() : right_location);

  if (!_registers[to.value]) store_to_slot(work.reg, to);
  if (right_reg) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_load(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const ssa::TmpID to = ins.to.tmp_id();
  const u8 bytes = access_bytes(ins);
  const ScratchRegister work = work_register(ins, point);
  const ValueLocation address = location_of(ins.args[0]);
  const std::optional<ValueLocation> indexed = indexed_location(ins.args[0]);
  const bool pointer_pushed = !indexed && address.reg == register_a;
  const bool x_pushed = indexed && address.reg != register_x && is_register_used(register_x, point);
  if (pointer_pushed) push(register_a);
  if (x_pushed) push(register_x);
  if (indexed) load(ins.args[0], register_x);
  place(load_behavior(bytes), work.reg,
        indexed ? *indexed : memory_location(pointer_pushed ? stack_location() : address));
  if (bytes == 1 && ins.op.type().encoding == ssa::Encoding::Signed) place_sign_extension(work.reg);
  if (!_registers[to.value] && is_read(to)) {
    place_word(STW, work.reg, ins.to, 0);
    place_high_words(ins, work.reg, 1);
  }
  if (x_pushed) pop(register_x);
  if (pointer_pushed) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_store(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const ssa::Ref value = ins.args[0];
  // Place nothing to store undef, since any value will do. If volatile, the store must still access memory.
  if (value == ssa::undef && !_is_volatile) return;
  else if (ssa::load_store_size(ins) > word_bytes) return select_wide_access(ins, point);
  else if (const auto indexed = indexed_location(ins.args[1])) return select_indexed_store(ins, point, *indexed);
  const u8 bytes = access_bytes(ins);

  const ScratchRegister work = register_for_value(value, point);
  // Push the pointer if it is in A, or if loading the value would overwrite it.
  const ValueLocation address = location_of(ins.args[1]);
  const bool pointer_pushed = address.reg == register_a || (address.reg == work.reg && !location_of(value).reg);
  if (pointer_pushed) push(address.reg);
  load(value, work.reg);
  place(store_behavior(bytes), work.reg, memory_location(pointer_pushed ? stack_location() : address));
  if (pointer_pushed) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_indexed_store(const ssa::Ins &ins, ssa::ProgramPoint point,
                                               const ValueLocation &memory) {
  // find_indexed_addresses() skips a pointer that is also the stored value.
  if (ins.args[0] == ins.args[1]) throw std::logic_error("InstructionSelector: an indexed store of its own pointer");
  const ValueLocation value = location_of(ins.args[0]), index = location_of(ins.args[1]);
  // Only X can index, so store the value from A.
  const bool a_pushed = value.reg != register_a && (index.reg == register_a || is_register_used(register_a, point));
  const bool x_pushed = index.reg != register_x && (value.reg == register_x || is_register_used(register_x, point));
  if (a_pushed) push(register_a);
  if (x_pushed) push(register_x);
  if (index.reg != register_x) place(LDW, register_x, saved_location(index, x_pushed));
  if (value.reg == register_x) place(LDW, register_a, saved_location(value, x_pushed));
  else load(ins.args[0], register_a);
  place(store_behavior(access_bytes(ins)), register_a, memory);
  if (x_pushed) restore(register_x, point);
  if (a_pushed) restore(register_a, point);
}

void InstructionSelector::select_ext(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const ssa::TmpID to = ins.to.tmp_id();
  const ssa::Ref operand = ins.args[0];
  const ssa::DataType type = ins.op.type();
  const u32 source_words = type.bits == 32 ? 2 : 1;
  const ScratchRegister work = work_register(ins, point);
  if (source_words == 2) {
    for (u32 word = 0; word < source_words; ++word)
      place_move(work.reg, word_location(operand, word), word_location(ins.to, word), word_bytes);
  } else {
    if (type.bits == 8) {
      load_low_byte(operand, work.reg);
      if (type.encoding == ssa::Encoding::Signed) place_sign_extension(work.reg);
    } else load(operand, work.reg);
    if (!_registers[to.value]) place_word(STW, work.reg, ins.to, 0);
  }
  place_high_words(ins, work.reg, source_words);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_shift(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const std::optional<i64> constant = ssa::integer_constant(_info.fn, ins.args[1]);
  // expand_libcalls turns a shift by a variable count into a call.
  if (!constant) unsupported("a shift by a variable count");
  // A shift by the operand's width or more has an undefined result, so any value will do. The cast to u64 makes a
  // negative count exceed every width.
  if (static_cast<u64>(*constant) >= 8 * ssa::size_of(ins.cls)) return;
  const u32 count = static_cast<u32>(*constant);
  if (ssa::size_of(ins.cls) > word_bytes) return select_wide_shift(ins, point, count);

  const ssa::TmpID to = ins.to.tmp_id();
  const ssa::Ref operand = ins.args[0];
  const ScratchRegister work = work_register(ins, point);
  const ValueLocation from = location_of(operand);
  // place_shifted_word() reads only memory and immediates, so use load() for a register or stack address.
  if (from.reg || from.is_slot_address) {
    load(operand, work.reg);
    if (count != 0) place_shift(ins.op.op, work.reg, count);
  } else place_shifted_word(ins.op.op, from, work.reg, count);
  if (!_registers[to.value]) store_to_slot(work.reg, to);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::place_shifted_word(ssa::Op op, const ValueLocation &from, ralloc::RegisterID reg, u32 count) {
  if (op == ssa::Op::Shr && count >= 8 && count <= 14 && is_word_in_memory(from)) {
    // LDBr zero-extends the high byte, so ASRr needs no ANDr. A shift by 15 is shorter as a rotation.
    place(LDB, reg, from);
    if (count > 8) place_shift(ssa::Op::Sar, reg, count - 8);
  } else {
    place(LDW, reg, from);
    if (count != 0) place_shift(op, reg, count);
  }
}

void InstructionSelector::place_shift(ssa::Op op, ralloc::RegisterID reg, u32 count) {
  if (op == ssa::Op::Sar && count == word_bits - 1) return place_sign_copies(reg);

  // A rotation passes through C, so it cycles 17 bits. A large shl or shr takes fewer instructions as a rotation in the
  // opposite direction. shr reaches that point first, since its ASRr form also needs an ANDr.
  const bool rotates = (op == ssa::Op::Shl && count > 10) || (op == ssa::Op::Shr && count > 8);
  const pep::SharedOpBehavior behavior = op == ssa::Op::Shl ? (rotates ? ROR : ASL) : (rotates ? ROL : ASR);
  for (u32 step = 0; step < (rotates ? word_bits + 1 - count : count); ++step) place(behavior, reg);

  // Clear the vacated bits, which hold sign copies after ASRr, or wrapped bits and C after a rotation.
  if (op == ssa::Op::Shr || rotates) {
    const u64 ones = bits::mask(word_bytes), kept = op == ssa::Op::Shl ? ones << count : ones >> count;
    place(AND, reg, pep::AddrMode::I, word_immediate(kept & ones, Radix::Hexadecimal));
  }
}

void InstructionSelector::place_sign_extension(ralloc::RegisterID reg) {
  const Immediate sign_bit = word_immediate(0x80, Radix::Hexadecimal);
  place(XOR, reg, pep::AddrMode::I, sign_bit);
  place(SUB, reg, pep::AddrMode::I, sign_bit);
}

void InstructionSelector::place_sign_copies(ralloc::RegisterID reg) {
  // ASLr moves the sign into C, which LDWr keeps.
  place(ASL, reg);
  place(LDW, reg, pep::AddrMode::I, word_immediate(0));
  place(ROL, reg);
  place(NEG, reg);
}

core::symbol::Entry *InstructionSelector::next_local_label() {
  if (_next_local_label == _local_labels.size()) _local_labels.push_back(_streamer.context().local_symbol());
  return _local_labels[_next_local_label++];
}

ValueLocation InstructionSelector::location_of(ssa::Ref ref) const {
  // undef may be any value, so choose 0, as the interpreter does.
  if (ref == ssa::undef) return immediate_location(0);
  else if (!ref.is_tmp()) {
    const std::optional<ssa::BaseOffset> constant = ssa::constant_base_offset(_info.fn, ref);
    if (!constant) unsupported("a constant other than an integer or an address");
    return location_of(*constant);
  }

  const ssa::TmpID tmp = ref.tmp_id();
  if (const ssa::BaseOffset *known = _info.base_offsets.find(tmp)) return location_of(*known);
  else if (const ralloc::RegisterID reg = _registers[tmp.value]) return {reg};
  else if (const auto memory = equivalent_memory_location(tmp)) return *memory;
  else if (_labels[tmp.value]) return slot_location(tmp);
  else unsupported("a temporary with neither a register nor a slot label");
}

ValueLocation InstructionSelector::location_of(const ssa::BaseOffset &value) const {
  if (const auto *symbol = std::get_if<bts::StringID>(&value.base)) return symbol_location(*symbol, value.offset);
  else if (const auto *slot = std::get_if<ssa::TmpID>(&value.base)) {
    ValueLocation ret = slot_location(*slot, value.offset);
    ret.is_slot_address = true;
    return ret;
  } else return immediate_location(value.offset);
}

std::optional<ValueLocation> InstructionSelector::equivalent_memory_location(ssa::TmpID tmp) const {
  const auto &address = _info.equivalent_memory[tmp.value];
  if (!address || _registers[tmp.value]) return std::nullopt;
  return memory_location(location_of(*address));
}

const ssa::IndexedAddress *InstructionSelector::find_indexed_address(ssa::TmpID pointer) const {
  const auto &indexed = _info.indexed_addresses[pointer.value];
  if (!indexed) return nullptr;
  // For a symbol or integer, indexing saves an instruction only if X holds the pointer.
  else if (!ssa::base_tmp(indexed->known_address) && _registers[pointer.value] != register_x) return nullptr;
  return &*indexed;
}

std::optional<ValueLocation> InstructionSelector::indexed_location(ssa::Ref pointer) const {
  if (!pointer.is_tmp()) return std::nullopt;
  const ssa::IndexedAddress *indexed = find_indexed_address(pointer.tmp_id());
  if (!indexed) return std::nullopt;
  return indexed_memory_location(location_of(indexed->known_address));
}

ValueLocation InstructionSelector::word_location(ssa::Ref ref, u32 word) const {
  if (ref == ssa::undef) return immediate_location(0);

  std::optional<ssa::BaseOffset> constant;
  if (!ref.is_tmp()) constant = ssa::constant_base_offset(_info.fn, ref);
  else if (const ssa::BaseOffset *known = _info.base_offsets.find(ref.tmp_id())) constant = *known;
  else if (_registers[ref.index]) throw std::logic_error("InstructionSelector: a wide temporary has a register");
  else {
    const u32 offset = word_offset(ssa::size_of(_info.fn.tmps[ref.index].cls), word);
    if (const auto memory = equivalent_memory_location(ref.tmp_id())) return with_offset(*memory, offset);
    else return slot_location(ref.tmp_id(), offset);
  }

  if (!constant || constant->has_base()) unsupported("a wide constant other than an integer");
  return immediate_location(constant->offset >> (8 * word_bytes * word));
}

void InstructionSelector::place_word(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, ssa::Ref ref, u32 word) {
  place(behavior, reg, word_location(ref, word));
}

ValueLocation InstructionSelector::slot_location(ssa::TmpID tmp, i64 offset) const {
  const SymbolReference reference{.target = {.symbol = _labels[tmp.value], .addend = offset}, .size = word_bytes};
  return {{}, pep::AddrMode::S, reference};
}

ValueLocation InstructionSelector::stack_location(u32 offset) const {
  // place() adds _pushed, so subtract it here.
  return {{}, pep::AddrMode::S, word_immediate(u64{offset} - _pushed)};
}

ValueLocation InstructionSelector::saved_location(const ValueLocation &location, bool x_pushed) const {
  if (!location.reg) return location;
  else return stack_location(location.reg == register_a && x_pushed ? word_bytes : 0);
}

ValueLocation InstructionSelector::symbol_location(bts::StringID name, i64 offset) const {
  return {{}, pep::AddrMode::I, symbol_reference(_streamer.context(), _info.module.names.text(name), offset)};
}

InstructionSelector::ScratchRegister InstructionSelector::work_register(const ssa::Ins &ins, ssa::ProgramPoint point) {
  if (const ralloc::RegisterID reg = _registers[ins.to.tmp_id().value]) return {reg};
  const std::span<const ssa::TmpID> live = _info.liveness.live_after(point);
  for (const ssa::Ref operand : ins.args) {
    if (!operand.is_tmp() || std::ranges::find(live, operand.tmp_id()) != live.end()) continue;
    else if (const ralloc::RegisterID reg = location_of(operand).reg) return {reg};
  }
  return scavenge_register(point);
}

InstructionSelector::ScratchRegister InstructionSelector::scavenge_register(ssa::ProgramPoint point) {
  for (const ralloc::RegisterID reg : {register_a, register_x})
    if (!is_register_used(reg, point)) return {reg};
  push(register_a);
  return {.reg = register_a, .pushed = true};
}

bool InstructionSelector::is_register_used(ralloc::RegisterID reg, ssa::ProgramPoint point) const {
  // Ignore the result, since the instruction writes it last. Callers must push an operand sharing the result's register
  // before overwriting that register.
  const ssa::Ref result = point.ins() ? point.ins()->to : ssa::Ref{};
  const auto holds = [&](ssa::TmpID tmp) { return ssa::Ref::tmp(tmp) != result && _registers[tmp.value] == reg; };
  return std::ranges::any_of(_info.liveness.live_after(point), holds);
}

bool InstructionSelector::is_read(ssa::TmpID tmp) const { return !_info.use_defs.uses(tmp).empty(); }

bool InstructionSelector::shares_slot(ssa::Ref ref, ssa::TmpID tmp) const {
  if (_streamer.in_trial() || !ref.is_tmp()) return false;
  const ssa::TmpID source = ref.tmp_id();
  return !_registers[source.value] && !_registers[tmp.value] && !_info.base_offsets.find(source) &&
         _frame.offsets[source.value] == _frame.offsets[tmp.value];
}

void InstructionSelector::load(ssa::Ref ref, ralloc::RegisterID reg) {
  const ValueLocation from = location_of(ref);
  if (from.reg) copy_register(from.reg, reg);
  else if (!from.is_slot_address) place(LDW, reg, from);
  // MOVSPA writes only A, so compute a slot address there.
  else if (reg == register_a) place_stack_address(from);
  else {
    push(register_a);
    place_stack_address(from);
    copy_register(register_a, reg);
    pop(register_a);
  }
}

void InstructionSelector::load_low_byte(ssa::Ref ref, ralloc::RegisterID reg) {
  const ValueLocation from = location_of(ref);
  // Memory holds the low byte of a word at offset 1, and LDBr clears the high byte of the register.
  if (is_word_in_memory(from)) place(LDB, reg, with_offset(from, 1));
  else {
    load(ref, reg);
    place(AND, reg, pep::AddrMode::I, word_immediate(bits::mask(1), Radix::Hexadecimal));
  }
}

InstructionSelector::ScratchRegister InstructionSelector::register_for_value(ssa::Ref ref, ssa::ProgramPoint point) {
  if (const ralloc::RegisterID reg = location_of(ref).reg) return {reg};
  else return scavenge_register(point);
}

void InstructionSelector::copy(ssa::Ref from, ssa::TmpID to, ssa::ProgramPoint point) {
  if (from == ssa::Ref::tmp(to)) return;
  else if (const ralloc::RegisterID reg = _registers[to.value]) return load(from, reg);
  const ScratchRegister value = register_for_value(from, point);
  load(from, value.reg);
  store_to_slot(value.reg, to);
  if (value.pushed) pop(value.reg);
}

void InstructionSelector::store_to_slot(ralloc::RegisterID reg, ssa::TmpID tmp) { place(STW, reg, slot_location(tmp)); }

// Copy through the stack, since no Pep/10 instruction moves one register to the other.
void InstructionSelector::copy_register(ralloc::RegisterID from, ralloc::RegisterID to) {
  if (from == to) return;
  push(from);
  pop(to);
}

void InstructionSelector::push(ralloc::RegisterID reg) {
  reserve_bytes(word_bytes);
  place(STW, reg, stack_location());
}

void InstructionSelector::pop(ralloc::RegisterID reg) {
  place(LDW, reg, stack_location());
  drop_word();
}

void InstructionSelector::drop_word() { drop_bytes(word_bytes); }

void InstructionSelector::restore(ralloc::RegisterID reg, ssa::ProgramPoint point) {
  if (is_register_used(reg, point)) pop(reg);
  else drop_word();
}

void InstructionSelector::place_stack_address(const ValueLocation &location) {
  place(MOVSPA);
  place(ADD, register_a, pep::AddrMode::I, with_offset(location.operand, _pushed));
}

void InstructionSelector::reserve_bytes(u32 bytes) {
  if (bytes == 0) return;
  place(SUBSP, pep::AddrMode::I, word_immediate(bytes));
  _pushed += bytes;
}

void InstructionSelector::drop_bytes(u32 bytes) {
  if (bytes == 0) return;
  place(ADDSP, pep::AddrMode::I, word_immediate(bytes));
  _pushed -= bytes;
}

void InstructionSelector::place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, pep::AddrMode mode,
                                Operand operand) {
  using enum pep::AddrMode;
  const pep::InstructionDefinition *row = instruction_rows[std::to_underlying(behavior)][reg.value];
  if (!row) throw std::logic_error("InstructionSelector: no instruction has the behavior and target register");
  if (mode == S || mode == SF || mode == SX || mode == SFX) operand = with_offset(operand, _pushed);
  _streamer.append_instruction({.row = row, .mode = mode, .is_volatile = _is_volatile, .operand = operand});
}

void InstructionSelector::place(pep::SharedOpBehavior behavior, pep::AddrMode mode, Operand operand) {
  place(behavior, ralloc::RegisterID{}, mode, operand);
}

void InstructionSelector::place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, const ValueLocation &location) {
  place(behavior, reg, location.mode, location.operand);
}

void InstructionSelector::place(pep::SharedOpBehavior behavior, const ValueLocation &location) {
  place(behavior, ralloc::RegisterID{}, location);
}

} // namespace pepp::tc::backend::pep10
