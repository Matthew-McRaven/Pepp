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
#include "core/compile/backend/riscv/instruction_selection.hpp"
#include <algorithm>
#include <bit>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/compile/ir_tac/memory_access.hpp"
#include "core/compile/ir_tac/transforms/destruct_ssa.hpp"
#include "core/compile/ir_tac/transforms/eliminate_dead_code.hpp"
#include "core/compile/ir_tac/traversal.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;

// TODO: accept the floating-point classes.
void check_class(ValueClass cls) {
  if (cls != ValueClass::I32 && cls != ValueClass::None)
    unsupported(fmt::format("a value of class {}", to_string(cls)));
}

// Returns a stack slot for each static alloc, indexed by TmpID, and a null Ref for any other temporary.
std::vector<Ref> assign_stack_slots(Function &fn) {
  std::vector<Ref> ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (ins.op.opcode == Opcode::Alloc) {
        if (!is_static_alloc(fn, *block, ins)) unsupported("an alloc of variable size");
        const u64 size = static_cast<u64>(*integer_constant(fn, ins.args[0]));
        ret[ins.to.index] = fn.new_stack_slot({.size = size, .alignment = ins.op.alignment()});
      }
  return ret;
}

// Returns a bit set indexed by TmpID, marking each temporary used only as the address of loads and stores.
bts::DynamicBitset find_addresses(const Function &fn, const UseDefLists &lists) {
  bts::DynamicBitset ret(fn.tmps.size());
  for (u32 i = 1; i < fn.tmps.size(); ++i)
    if (std::ranges::all_of(lists.uses(TmpID{i}), [&](const Use &use) {
          return use.kind == UseKind::Ins && is_load_or_store_at(*use.point.ins(), TmpID{i});
        }))
      ret.set(i);
  return ret;
}

class InstructionSelector {
public:
  // The analyses must describe the function as passed in.
  InstructionSelector(Function &fn, const BaseOffsets &offsets, const UseDefLists &lists)
      : _fn(fn), _builder(fn), _offsets(offsets), _addresses(find_addresses(fn, lists)),
        _slots(assign_stack_slots(fn)) {}

  void run() {
    rewrite_instructions(_fn, _builder, [&](const Ins &ins) { select(ins); });
    // Iterate over a copy, since select_switch() adds blocks.
    const std::vector<Block *> blocks = _fn.blocks;
    for (Block *block : blocks) {
      _builder.switch_to_block(block);
      _builder.set_current_location(block->terminator.location);
      select_terminator(block->terminator);
    }
  }

private:
  // Returns the operand's low 32 bits, 0 for undef, or nullopt if it is not an integer constant.
  std::optional<i32> integer(Ref ref) const {
    if (ref == undef) return 0;
    return integer_constant(_fn, ref).transform([](i64 value) { return static_cast<i32>(value); });
  }

  // Returns the constant if an I-type instruction can encode it, and otherwise nullopt.
  std::optional<Ref> immediate(std::optional<i64> value) {
    if (!value || !is_immediate(*value)) return std::nullopt;
    return _fn.get_con({*value});
  }

  // Returns the stack slot or memory operand holding an address in the frame, or a null Ref for any other operand.
  Ref frame_address(Ref ref) {
    if (!ref.is_tmp()) return {};
    const auto address = _offsets.resolve(ref);
    const Ref slot = address ? slot_of(*address) : Ref{};
    return slot ? _fn.new_memory_operand(slot, address->offset) : Ref{};
  }
  Ref slot_of(const BaseOffset &address) const {
    const TmpID base = base_tmp(address);
    // Selection adds temporaries past the end of _slots.
    return base.value < _slots.size() ? _slots[base.value] : Ref{};
  }

  // Returns a register or temporary holding the operand, after copying a constant or an address in the frame.
  Ref in_register(Ref ref) {
    if (const Ref address = frame_address(ref))
      return _builder.append_instruction(Opcode::Copy, ValueClass::I32, {address});
    else if (integer(ref) == 0) return zero;
    else if (ref.kind != RefKind::Con) return ref;
    else return _builder.append_instruction(Opcode::Copy, ValueClass::I32, {ref});
  }

  // Returns the address as an operand of a load or store.
  Ref memory_operand(Ref ref) {
    if (const Ref address = frame_address(ref)) return address;
    const auto address = _offsets.resolve(ref);
    if (!address) return ref.kind == RefKind::Con ? in_register(ref) : ref;
    else if (const auto symbol = base_symbol(*address)) return _fn.get_con({SymbolAddress{symbol, address->offset}});
    else if (!address->has_base())
      return is_immediate(address->offset) ? _fn.new_memory_operand(zero, address->offset) : in_register(ref);
    else if (_addresses.test(ref.index) && is_immediate(address->offset))
      return _fn.new_memory_operand(Ref::tmp(base_tmp(*address)), address->offset);
    else return ref;
  }

  Ref append(Operation op, Ref lhs, Ref rhs) { return _builder.append_instruction(op, ValueClass::I32, {lhs, rhs}); }
  void append_result(const Ins &ins, Operation op, Ref lhs, Ref rhs = {}) {
    _builder.append_instruction({op, ValueClass::I32, ins.to, {lhs, rhs}});
  }

  void select(const Ins &ins) {
    using enum Opcode;
    check_class(ins.cls);
    switch (ins.op.opcode) {
    case Add: [[fallthrough]];
    case And: [[fallthrough]];
    case Or: [[fallthrough]];
    case Xor: return select_commutative(ins);
    case Sub: return select_subtraction(ins);
    case Neg: return append_result(ins, Sub, zero, in_register(ins.args[0]));
    case Sar: [[fallthrough]];
    case Shr: [[fallthrough]];
    case Shl: return select_shift(ins);
    case Cmp: return select_comparison(ins);
    case Ext: return select_extension(ins);
    case Copy: return select_copy(ins);
    case Load: return append_result(ins, ins.op, memory_operand(ins.args[0]));
    case Store: {
      if (ins.op.type().bits > word.bits || ins.op.type().encoding == Encoding::Float)
        unsupported(fmt::format("a store of type {}", to_string(ins.op.type())));
      const Ref value = in_register(ins.args[0]);
      return _builder.append_instruction({ins.op, ValueClass::None, {}, {value, memory_operand(ins.args[1])}});
    }
    case Call: return _builder.append_instruction({Call, ins.cls, ins.to, {callee(ins.args[0]), ins.args[1]}});
    // assign_stack_slots() replaced each alloc by a slot.
    case Alloc: [[fallthrough]];
    case Nop: return;
    case Mul: [[fallthrough]];
    case Div: [[fallthrough]];
    case Rem: [[fallthrough]];
    case Udiv: [[fallthrough]];
    case Urem: throw std::logic_error("select_instructions: RV32I has no multiplication or division");
    default: unsupported(fmt::format("the operation {}", opcode_info(ins.op.opcode).name));
    }
  }

  void select_commutative(const Ins &ins) {
    auto [lhs, rhs] = ins.args;
    if (integer(lhs)) std::swap(lhs, rhs);
    const auto constant = immediate(integer(rhs));
    lhs = in_register(lhs);
    append_result(ins, ins.op, lhs, constant ? *constant : in_register(rhs));
  }

  void select_subtraction(const Ins &ins) {
    const Ref lhs = in_register(ins.args[0]);
    const auto negated = integer(ins.args[1]).transform([](i64 value) { return -value; });
    if (const auto constant = immediate(negated)) append_result(ins, Opcode::Add, lhs, *constant);
    else append_result(ins, Opcode::Sub, lhs, in_register(ins.args[1]));
  }

  void select_shift(const Ins &ins) {
    const Ref lhs = in_register(ins.args[0]);
    // The shifts read only the low 5 bits of the count.
    const auto count = immediate(integer(ins.args[1]).transform([](i32 value) { return value & 31; }));
    append_result(ins, ins.op, lhs, count ? *count : in_register(ins.args[1]));
  }

  void select_extension(const Ins &ins) {
    const DataType type = ins.op.type();
    const Ref value = in_register(ins.args[0]);
    if (type == DataType{Encoding::Unsigned, 8})
      return append_result(ins, Opcode::And, value, _fn.get_con({i64{0xFF}}));
    const Ref count = _fn.get_con({i64{word.bits - type.bits}});
    const auto right = type.encoding == Encoding::Signed ? Opcode::Sar : Opcode::Shr;
    append_result(ins, right, append(Opcode::Shl, value, count), count);
  }

  void select_copy(const Ins &ins) {
    const Ref address = frame_address(ins.args[0]);
    // The assembler printer loads any constant into a register.
    append_result(ins, Opcode::Copy, address ? address : ins.args[0]);
  }

  Ref callee(Ref ref) { return symbol_address(_fn, ref) ? ref : in_register(ref); }

  // RV32I compares into a register only with slt and sltu, so derive the other predicates from these.
  void select_comparison(const Ins &ins) {
    using enum Predicate;
    check_comparison(ins.op);
    auto [lhs, rhs] = ins.args;
    auto predicate = ins.op.predicate();
    const Ref one = _fn.get_con({i64{1}});
    if (is_equality(predicate)) {
      const Ref difference = append_difference(lhs, rhs);
      if (predicate == Eq) append_result(ins, compare(Ult), difference, one);
      else append_result(ins, compare(Ult), zero, difference);
      return;
    }
    if (is_gt(predicate) || is_le(predicate)) {
      std::swap(lhs, rhs);
      predicate = swapped_predicate(predicate);
    }
    const bool is_inverted = predicate == Sge || predicate == Uge;
    if (is_inverted) predicate = *inverse_predicate(predicate);
    lhs = in_register(lhs);
    const auto constant = immediate(integer(rhs));
    rhs = constant ? *constant : in_register(rhs);
    if (is_inverted) append_result(ins, Opcode::Xor, append(compare(predicate), lhs, rhs), one);
    else append_result(ins, compare(predicate), lhs, rhs);
  }

  // Returns a value equal to zero only for equal operands.
  Ref append_difference(Ref lhs, Ref rhs) {
    if (integer(lhs)) std::swap(lhs, rhs);
    const auto constant = integer(rhs);
    lhs = in_register(lhs);
    if (constant == 0) return lhs;
    const auto encoded = immediate(constant);
    return append(Opcode::Xor, lhs, encoded ? *encoded : in_register(rhs));
  }

  static Operation compare(Predicate predicate) { return {Opcode::Cmp, predicate, word}; }
  static void check_comparison(const Operation &op) {
    if (op.type().bits != word.bits || op.type().encoding == Encoding::Float)
      unsupported(fmt::format("a comparison of type {}", to_string(op.type())));
  }

  void select_terminator(Terminator &terminator) {
    using enum Predicate;
    for (BlockCall &successor : terminator.successors)
      for (Ref &arg : successor.args)
        if (frame_address(arg)) arg = in_register(arg);
    if (terminator.op == TerminatorOp::Switch) return select_switch(terminator);
    else if (terminator.op != TerminatorOp::Brif) return;
    if (!terminator.has_comparison()) {
      terminator.comparison = compare(Ne);
      terminator.rhs = zero;
    }
    check_comparison(terminator.comparison);
    terminator.arg = in_register(terminator.arg);
    terminator.rhs = in_register(terminator.rhs);
    // RV32I has no branch on greater-than or less-or-equal.
    const Predicate predicate = terminator.comparison.predicate();
    if (is_gt(predicate) || is_le(predicate)) {
      std::swap(terminator.arg, terminator.rhs);
      terminator.comparison = compare(swapped_predicate(predicate));
    }
  }

  // Ends the block with a range check, and a new block with a switch on an offset into the jump table.
  void select_switch(Terminator &terminator) {
    std::vector<i64> values;
    for (const i64 value : terminator.case_values) values.push_back(static_cast<i32>(value));
    const auto [low, high] = std::ranges::minmax(values);
    const Ref index = append_sum(in_register(terminator.arg), -low);
    const Ref count = in_register(_fn.get_con({high - low + 1}));
    Block *table = _fn.new_block({});
    Terminator offset_switch = std::exchange(terminator, {.op = TerminatorOp::Brif,
                                                          .arg = index,
                                                          .successors = {{table}, terminator.successors.front()},
                                                          .comparison = compare(Predicate::Ult),
                                                          .rhs = count,
                                                          .location = terminator.location});
    _builder.switch_to_block(table);
    offset_switch.arg = append(Opcode::Shl, index, _fn.get_con({i64{std::countr_zero(word_bytes)}}));
    for (std::size_t i = 0; i < values.size(); ++i) offset_switch.case_values[i] = word_bytes * (values[i] - low);
    table->terminator = std::move(offset_switch);
  }
  Ref append_sum(Ref lhs, i64 constant) {
    const auto encoded = immediate(constant);
    return append(Opcode::Add, lhs, encoded ? *encoded : in_register(_fn.get_con({constant})));
  }

  Function &_fn;
  Builder _builder;
  const BaseOffsets &_offsets;
  // Indexed by TmpID. Marks each temporary used only as an address.
  bts::DynamicBitset _addresses;
  // Indexed by TmpID. Null for a temporary other than a static alloc.
  std::vector<Ref> _slots;
};
} // namespace

void select_instructions(Function &fn) {
  for (const Block *block : fn.blocks)
    for (const TmpID param : block->params) check_class(fn.tmps[param.value].cls);
  move_comparisons(fn);
  const ControlFlowGraph cfg(fn);
  const UseDefLists lists(fn);
  const BaseOffsets offsets(fn, cfg, lists);
  InstructionSelector(fn, offsets, lists).run();
  eliminate_dead_code(fn);
}

} // namespace pepp::tc::backend::riscv
