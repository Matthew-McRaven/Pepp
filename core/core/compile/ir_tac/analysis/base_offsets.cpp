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

#include "core/compile/ir_tac/analysis/base_offsets.hpp"

namespace pepp::tc::tac {

std::optional<BaseOffset> constant_base_offset(const Function &fn, Ref ref) {
  if (const auto integer = integer_constant(fn, ref)) return BaseOffset{{}, *integer};
  else if (const auto *address = std::get_if<SymbolAddress>(&fn.cons[ref.index].value))
    return BaseOffset{address->symbol, address->offset};
  return std::nullopt;
}

BaseOffsets::BaseOffsets(const Function &fn, const ControlFlowGraph &cfg, const UseDefLists &lists)
    : _fn(fn), _offsets(fn.tmps.size()), _offsets_from_unknown(fn.tmps.size()) {
  const auto known_operand = [&](Ref ref) { return find(ref); };
  const auto any_operand = [&](Ref ref) { return resolve(ref); };
  // Returns nullopt unless the result is a base plus offset. Offsets are untruncated u64 sums, since signed overflow is
  // undefined.
  const auto evaluate = [&](const Ins &ins, const auto &operand) -> std::optional<BaseOffset> {
    switch (ins.op.opcode) {
    case Opcode::Alloc: return BaseOffset{ins.to.tmp_id(), 0};
    // The result of a call returning an aggregate is an address in the caller's frame, like an Alloc's.
    case Opcode::Call:
      if (call_site(fn, ins).signature.result.aggregate) return BaseOffset{ins.to.tmp_id(), 0};
      else return std::nullopt;
    case Opcode::Copy: return operand(ins.args[0]);
    case Opcode::Add: {
      const auto left = operand(ins.args[0]), right = operand(ins.args[1]);
      if (!left || !right || (left->has_base() && right->has_base())) return std::nullopt;
      const u64 sum = static_cast<u64>(left->offset) + static_cast<u64>(right->offset);
      return BaseOffset{left->has_base() ? left->base : right->base, static_cast<i64>(sum)};
    }
    case Opcode::Sub: {
      const auto left = operand(ins.args[0]), right = operand(ins.args[1]);
      if (!left || !right || right->has_base()) return std::nullopt;
      const u64 difference = static_cast<u64>(left->offset) - static_cast<u64>(right->offset);
      return BaseOffset{left->base, static_cast<i64>(difference)};
    }
    default: return std::nullopt;
    }
  };

  // A byval parameter holds its argument's address. Call lowering leaves the entry block without parameters.
  const std::vector<TmpID> &params = fn.entry()->params;
  for (std::size_t i = 0; i < params.size(); ++i)
    if (fn.signature.params[i].is_byval()) {
      const TmpID param = params[i];
      if (lists.def_count(param) == 1) _offsets[param.value] = BaseOffset{param, 0};
    }

  // Reverse postorder visits a definition before its dominated uses.
  for (const Block *block : cfg.rpo)
    for (const Ins &ins : block->ins)
      if (ins.to.is_tmp() && is_integer(ins.cls) && lists.def_count(ins.to.tmp_id()) == 1) {
        // find() returns only results computed from known bases, so try those first.
        std::optional<BaseOffset> value = evaluate(ins, known_operand);
        const bool known = value.has_value();
        if (!known) value = evaluate(ins, any_operand);
        if (value) {
          value->offset = sign_extend(static_cast<u64>(value->offset), ins.cls);
          (known ? _offsets : _offsets_from_unknown)[ins.to.index] = value;
        }
      }
}

const BaseOffset *BaseOffsets::find(TmpID tmp) const {
  const std::optional<BaseOffset> &entry = _offsets.at(tmp.value);
  return entry ? &*entry : nullptr;
}

std::optional<BaseOffset> BaseOffsets::find(Ref ref) const {
  if (!ref.is_tmp()) return resolve(ref);
  const BaseOffset *known = find(ref.tmp_id());
  return known ? std::optional{*known} : std::nullopt;
}

std::optional<BaseOffset> BaseOffsets::resolve(Ref ref) const {
  if (ref.is_tmp()) {
    if (const BaseOffset *known = find(ref.tmp_id())) return *known;
    return _offsets_from_unknown[ref.index].value_or(BaseOffset{ref.tmp_id(), 0});
  } else if (ref.kind != RefKind::Con) return std::nullopt;
  else return constant_base_offset(_fn, ref);
}

std::optional<IndexedAddress> indexed_address(const Ins &ins, const BaseOffsets &base_offsets) {
  if (ins.op.opcode != Opcode::Add) return std::nullopt;
  const auto left = base_offsets.find(ins.args[0]), right = base_offsets.find(ins.args[1]);
  if (left && !right && ins.args[1].is_tmp()) return IndexedAddress{*left, ins.args[1].tmp_id()};
  else if (right && !left && ins.args[0].is_tmp()) return IndexedAddress{*right, ins.args[0].tmp_id()};
  return std::nullopt;
}

} // namespace pepp::tc::tac
