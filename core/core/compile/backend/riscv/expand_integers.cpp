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
#include "core/compile/backend/riscv/expand_integers.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <utility>
#include <vector>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/builder.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;

// The words of a 64-bit integer.
struct Halves {
  Ref low, high;
};

class IntegerExpander {
public:
  explicit IntegerExpander(Function &fn) : _fn(fn), _builder(fn), _halves(fn.tmps.size()), _params(fn.blocks.size()) {}

  void run() {
    // A definition comes before its uses in reverse postorder, except for the arguments of a back edge.
    const ControlFlowGraph cfg(_fn);
    for (Block *block : cfg.rpo) expand_params(*block);
    for (Block *block : cfg.rpo) {
      const std::vector<Ins> old = std::exchange(block->ins, {});
      _builder.switch_to_block(block);
      for (const Ins &ins : old) {
        _builder.set_current_location(ins.location());
        expand(ins);
      }
      if (block->terminator.op == TerminatorOp::Brif) expand_condition(block->terminator);
    }
    for (Block *block : cfg.rpo)
      for (BlockCall &successor : block->terminator.successors) expand_arguments(successor);
    // expand_arguments() reads the old parameters, so replace them last.
    for (Block *block : cfg.rpo) block->params = std::move(_params[block->id]);
  }

private:
  bool is_i64(Ref ref) const { return ref.is_tmp() && _fn.tmps[ref.index].cls == ValueClass::I64; }
  bool is_constant(Ref ref, i32 value) const {
    const auto constant = integer_constant(_fn, ref);
    return constant && static_cast<i32>(*constant) == value;
  }
  Ref constant(i32 value) { return _fn.get_con({i64{value}}); }

  void expand_params(const Block &block) {
    for (const TmpID param : block.params)
      if (is_i64(Ref::tmp(param))) {
        const Halves words{_fn.new_tmp(ValueClass::I32), _fn.new_tmp(ValueClass::I32)};
        _halves[param.value] = words;
        _params[block.id].insert(_params[block.id].end(), {words.low.tmp_id(), words.high.tmp_id()});
      } else _params[block.id].push_back(param);
  }

  void expand_arguments(BlockCall &successor) {
    std::vector<Ref> args;
    for (std::size_t i = 0; i < successor.args.size(); ++i)
      if (is_i64(Ref::tmp(successor.block->params[i]))) {
        const auto [low, high] = halves(successor.args[i]);
        args.insert(args.end(), {low, high});
      } else args.push_back(successor.args[i]);
    successor.args = std::move(args);
  }

  void expand_condition(Terminator &brif) {
    _builder.set_current_location(brif.location);
    // Selection reads only the low word of a constant, so replace it with 0 or 1.
    if (const auto value = integer_constant(_fn, brif.arg)) brif.arg = constant(*value != 0);
    else if (is_i64(brif.arg)) {
      const auto [low, high] = halves(brif.arg);
      brif.arg = append(Opcode::Or, low, high);
    }
  }

  Halves halves(Ref ref) {
    if (ref.is_tmp()) return _halves[ref.index];
    else if (ref == undef) return {undef, undef};
    const i64 value = integer_constant(_fn, ref).value();
    return {constant(static_cast<i32>(value)), constant(static_cast<i32>(value >> 32))};
  }

  void expand(const Ins &ins) {
    const DataType type = ins.op.unchecked_type();
    if (ins.op.opcode == Opcode::Store && type == double_word) return expand_store(ins);
    else if (ins.op.opcode == Opcode::Trunc && type == double_word)
      return _builder.append_instruction({Opcode::Copy, ins.cls, ins.to, {halves(ins.args[0]).low}});
    else if (ins.op.opcode == Opcode::Cmp && type == double_word) return expand_comparison(ins);
    else if (ins.cls != ValueClass::I64) return _builder.append_instruction(ins);
    _halves[ins.to.index] = expand_result(ins);
  }

  Halves expand_result(const Ins &ins) {
    const auto [lhs, rhs] = ins.args;
    switch (ins.op.opcode) {
    case Opcode::Add: return add(halves(lhs), halves(rhs));
    case Opcode::Sub: return subtract(halves(lhs), halves(rhs));
    case Opcode::Neg: return subtract({constant(0), constant(0)}, halves(lhs));
    case Opcode::And: [[fallthrough]];
    case Opcode::Or: [[fallthrough]];
    case Opcode::Xor: {
      const auto [left, right] = std::pair(halves(lhs), halves(rhs));
      return {append(ins.op, left.low, right.low), append(ins.op, left.high, right.high)};
    }
    case Opcode::Shl: return shift_left(halves(lhs), shift_count(rhs));
    case Opcode::Shr: [[fallthrough]];
    case Opcode::Sar: return shift_right(ins.op, halves(lhs), shift_count(rhs));
    case Opcode::Copy: return halves(lhs);
    case Opcode::Load: return load(ins);
    case Opcode::Ext: return extend(ins.op.type(), lhs);
    case Opcode::Cmp: return {_builder.append_instruction(ins.op, ValueClass::I32, {lhs, rhs}), constant(0)};
    default: unsupported(fmt::format("the operation {} on a value of class i64", opcode_info(ins.op.opcode).name));
    }
  }

  // Appends the operation, unless a constant operand already decides the result.
  Ref append(Operation op, Ref lhs, Ref rhs) {
    const auto identity = opcode_info(op.opcode).identity;
    if (identity && is_constant(rhs, static_cast<i32>(*identity))) return lhs;
    else if (identity && is_commutative(op) && is_constant(lhs, static_cast<i32>(*identity))) return rhs;
    else if (op.opcode == Opcode::And && (is_constant(lhs, 0) || is_constant(rhs, 0))) return constant(0);
    else if (op.opcode == Opcode::And && is_constant(rhs, -1)) return lhs;
    return _builder.append_instruction(op, ValueClass::I32, {lhs, rhs});
  }
  Ref append_comparison(Predicate predicate, Ref lhs, Ref rhs) {
    return _builder.append_instruction({Opcode::Cmp, predicate, word}, ValueClass::I32, {lhs, rhs});
  }
  // Returns a word of 0 or 1, used as a carry or borrow.
  Ref is_below(Ref lhs, Ref rhs) {
    return is_constant(rhs, 0) ? constant(0) : append_comparison(Predicate::Ult, lhs, rhs);
  }

  Halves add(Halves lhs, Halves rhs) {
    const Ref low = append(Opcode::Add, lhs.low, rhs.low);
    const Ref carry = is_below(low, rhs.low);
    return {low, append(Opcode::Add, append(Opcode::Add, lhs.high, rhs.high), carry)};
  }
  Halves subtract(Halves lhs, Halves rhs) {
    const Ref borrow = is_below(lhs.low, rhs.low);
    const Ref high = append(Opcode::Sub, append(Opcode::Sub, lhs.high, rhs.high), borrow);
    return {append(Opcode::Sub, lhs.low, rhs.low), high};
  }

  // Shifts of 64 or more are undefined. expand_libcalls() already removed variable counts.
  i32 shift_count(Ref ref) const { return static_cast<i32>(integer_constant(_fn, ref).value() & 63); }

  Halves shift_left(Halves value, i32 count) {
    if (count >= 32) return {constant(0), append(Opcode::Shl, value.low, constant(count - 32))};
    else if (count == 0) return value;
    const Ref moved = append(Opcode::Shr, value.low, constant(32 - count));
    return {append(Opcode::Shl, value.low, constant(count)),
            append(Opcode::Or, append(Opcode::Shl, value.high, constant(count)), moved)};
  }
  // Callers must pass Shr or Sar.
  Halves shift_right(Operation op, Halves value, i32 count) {
    if (count >= 32) {
      const Ref high = op.opcode == Opcode::Sar ? append(op, value.high, constant(31)) : constant(0);
      return {append(op, value.high, constant(count - 32)), high};
    } else if (count == 0) return value;
    const Ref moved = append(Opcode::Shl, value.high, constant(32 - count));
    return {append(Opcode::Or, append(Opcode::Shr, value.low, constant(count)), moved),
            append(op, value.high, constant(count))};
  }

  Halves extend(DataType type, Ref value) {
    if (type.bits < 32) value = _builder.append_instruction({Opcode::Ext, type}, ValueClass::I32, {value});
    return extend_word(type, value);
  }
  Halves extend_word(DataType type, Ref low) {
    return {low, type.encoding == Encoding::Signed ? append(Opcode::Sar, low, constant(31)) : constant(0)};
  }

  Halves load(const Ins &ins) {
    const DataType type = ins.op.type();
    const auto load_at = [&](DataType narrow, Ref address) {
      return _builder.append_instruction(Operation::memory(Opcode::Load, narrow, ins.op.flags()), ValueClass::I32,
                                         {address});
    };
    if (type.bits != 0) return extend_word(type, load_at(type.bits < 32 ? type : DataType{}, ins.args[0]));
    const Ref low = load_at({}, ins.args[0]);
    return {low, load_at({}, high_address(ins.args[0]))};
  }
  void expand_store(const Ins &ins) {
    const auto [low, high] = halves(ins.args[0]);
    _builder.append_store(word, low, ins.args[1], ins.op.flags());
    _builder.append_store(word, high, high_address(ins.args[1]), ins.op.flags());
  }
  Ref high_address(Ref address) { return _builder.append_offset_address(ValueClass::I32, address, word_bytes); }

  void expand_comparison(const Ins &ins) {
    const Ref result = compare(ins.op.predicate(), halves(ins.args[0]), halves(ins.args[1]));
    if (ins.cls == ValueClass::I64) _halves[ins.to.index] = {result, constant(0)};
    // A branch reads ins.to, so retarget the comparison instead of appending a copy.
    else _builder.current()->ins.back().to = ins.to;
  }

  Ref compare(Predicate predicate, Halves lhs, Halves rhs) {
    if (is_equality(predicate)) {
      const Ref low = append(Opcode::Xor, lhs.low, rhs.low), high = append(Opcode::Xor, lhs.high, rhs.high);
      return append_comparison(predicate, append(Opcode::Or, low, high), constant(0));
    } else if (is_gt(predicate) || is_le(predicate)) return compare(swapped_predicate(predicate), rhs, lhs);
    else if (predicate == Predicate::Sge || predicate == Predicate::Uge)
      return append(Opcode::Xor, compare(*inverse_predicate(predicate), lhs, rhs), constant(1));
    // The low words decide only if the high words are equal.
    const Ref low = is_below(lhs.low, rhs.low);
    const Ref high = append_comparison(predicate, lhs.high, rhs.high);
    if (is_constant(low, 0)) return high;
    return append(Opcode::Or, high, append(Opcode::And, append_comparison(Predicate::Eq, lhs.high, rhs.high), low));
  }

  Function &_fn;
  Builder _builder;
  // Indexed by TmpID. Null until visited, and for a temporary of any other class.
  std::vector<Halves> _halves;
  // Indexed by Block::id. The replacement parameters.
  std::vector<std::vector<TmpID>> _params;
};
} // namespace

void expand_integers(Function &fn) { IntegerExpander(fn).run(); }

} // namespace pepp::tc::backend::riscv
