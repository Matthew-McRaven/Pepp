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

#include "core/compile/ssa/operation.hpp"

namespace pepp::tc::ssa {

OpFlags flags(const Operation &operation) noexcept {
  if (operation.op == Op::Cmp) return compare_flags(operation.predicate, operation.type).value_or(OpFlags{});
  return op_info(operation.op).flags;
}

bool accepts_class(const Operation &operation, ValueClass cls) noexcept {
  if (op_info(operation.op).first_operand[cls] == OperandKind::Invalid) return false;
  else if (operation.op == Op::Load && operation.type.bits != 0)
    return is_integer(cls) && operation.type.bits <= 8 * size_of(cls);
  return true;
}

} // namespace pepp::tc::ssa
