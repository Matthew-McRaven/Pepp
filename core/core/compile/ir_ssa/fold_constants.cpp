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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_ssa/fold_constants.hpp"
#include "core/compile/ir_ssa/interpret/arithmetic.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns nullopt unless the constant is an integer or address. An integer's symbol is missing.
std::optional<SymbolAddress> symbol_and_offset(const Con &con) {
  if (const auto *integer = std::get_if<i64>(&con.value)) return SymbolAddress{{}, *integer};
  else if (const auto *address = std::get_if<SymbolAddress>(&con.value)) return *address;
  return std::nullopt;
}

// Returns the result's symbol, missing for an integer result, or nullopt if the operation does not fold such operands.
// An address folds only when adding or subtracting an integer, or subtracting an address of the same symbol.
std::optional<bts::StringID> result_symbol(Op op, bts::StringID lhs, bts::StringID rhs) {
  if (!lhs && !rhs) return bts::StringID{};
  else if (op == Op::Add && !(lhs && rhs)) return lhs ? lhs : rhs;
  else if (op == Op::Sub && !rhs) return lhs;
  else if (op == Op::Sub && lhs == rhs) return bts::StringID{};
  return std::nullopt;
}

// Returns true for a signed division or remainder of the class's minimum value by -1, which may trap at run time
// although evaluate() wraps the result.
bool divides_minimum_by_minus_one(Op op, ValueClass cls, u64 lhs, u64 rhs) {
  // Compare bit patterns, since 65535 in i16 is also -1.
  const u64 ones = mask_of(cls), minimum = u64{1} << (width_of(cls) - 1);
  return (op == Op::Div || op == Op::Rem) && (lhs & ones) == minimum && (rhs & ones) == ones;
}

} // namespace

std::optional<Con> fold_constants(const Operation &operation, ValueClass cls, const Con &lhs, const Con &rhs) {
  const std::optional<SymbolAddress> left = symbol_and_offset(lhs), right = symbol_and_offset(rhs);
  if (!left || !right || is_floating(cls)) return std::nullopt;
  const std::optional<bts::StringID> symbol = result_symbol(operation.op, left->symbol, right->symbol);
  const u64 left_offset = static_cast<u64>(left->offset), right_offset = static_cast<u64>(right->offset);
  if (!symbol || divides_minimum_by_minus_one(operation.op, cls, left_offset, right_offset)) return std::nullopt;
  const auto result = evaluate(operation, cls, left_offset, right_offset);
  if (!result) return std::nullopt;
  const i64 offset = static_cast<i64>(bits::sign_extend(*result, size_of(cls)));
  if (*symbol) return Con{SymbolAddress{*symbol, offset}};
  return Con{offset};
}

} // namespace pepp::tc::ssa
