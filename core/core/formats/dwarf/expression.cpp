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

#include "core/formats/dwarf/expression.hpp"
#include <algorithm>
#include <utility>
#include "core/math/bitmanip/mask.hpp"

namespace {
struct OperandTableRow {
  pepp::bts::Operations first, last;
  std::array<pepp::bts::OperandEncoding, 2> encodings;
};

using enum pepp::bts::Operations;
using enum pepp::bts::OperandEncoding;
// Table 7.9 without the operations whose operands fit no OperandEncoding.
constexpr OperandTableRow operand_table[] = {
    {DW_OP_addr, DW_OP_addr, {address}},
    {DW_OP_deref, DW_OP_deref, {}},
    {DW_OP_const1u, DW_OP_const1u, {size1}},
    {DW_OP_const1s, DW_OP_const1s, {signed_size1}},
    {DW_OP_const2u, DW_OP_const2u, {size2}},
    {DW_OP_const2s, DW_OP_const2s, {signed_size2}},
    {DW_OP_const4u, DW_OP_const4u, {size4}},
    {DW_OP_const4s, DW_OP_const4s, {signed_size4}},
    {DW_OP_const8u, DW_OP_const8u, {size8}},
    {DW_OP_const8s, DW_OP_const8s, {signed_size8}},
    {DW_OP_constu, DW_OP_constu, {uleb}},
    {DW_OP_consts, DW_OP_consts, {sleb}},
    {DW_OP_dup, DW_OP_over, {}},
    {DW_OP_pick, DW_OP_pick, {size1}},
    {DW_OP_swap, DW_OP_plus, {}},
    {DW_OP_plus_uconst, DW_OP_plus_uconst, {uleb}},
    {DW_OP_shl, DW_OP_xor, {}},
    {DW_OP_bra, DW_OP_bra, {signed_size2}},
    {DW_OP_eq, DW_OP_ne, {}},
    {DW_OP_skip, DW_OP_skip, {signed_size2}},
    {DW_OP_lit0, DW_OP_reg31, {}},
    {DW_OP_breg0, DW_OP_breg31, {sleb}},
    {DW_OP_regx, DW_OP_regx, {uleb}},
    {DW_OP_fbreg, DW_OP_fbreg, {sleb}},
    {DW_OP_bregx, DW_OP_bregx, {uleb, sleb}},
    {DW_OP_piece, DW_OP_piece, {uleb}},
    {DW_OP_deref_size, DW_OP_xderef_size, {size1}},
    {DW_OP_nop, DW_OP_push_object_address, {}},
    {DW_OP_call2, DW_OP_call2, {size2}},
    {DW_OP_call4, DW_OP_call4, {size4}},
    {DW_OP_form_tls_address, DW_OP_call_frame_cfa, {}},
    {DW_OP_bit_piece, DW_OP_bit_piece, {uleb, uleb}},
    {DW_OP_stack_value, DW_OP_stack_value, {}},
    {DW_OP_addrx, DW_OP_constx, {uleb}},
    {DW_OP_regval_type, DW_OP_regval_type, {uleb, uleb}},
    {DW_OP_deref_type, DW_OP_xderef_type, {size1, uleb}},
    {DW_OP_convert, DW_OP_reinterpret, {uleb}},
};
} // namespace

std::optional<std::array<pepp::bts::OperandEncoding, 2>> pepp::bts::detail::operand_encodings(Operations op) {
  for (const auto &[first, last, encodings] : operand_table)
    if (first <= op && op <= last) return encodings;
  return std::nullopt;
}

pepp::bts::detail::ExpressionStack::ExpressionStack(u8 address_size) noexcept
    : _address_size(address_size) {}

void pepp::bts::detail::ExpressionStack::push(u64 value) { _entries.push_back(value & bits::mask(_address_size)); }

u64 pepp::bts::detail::ExpressionStack::pop() noexcept {
  if (_entries.empty()) {
    fail("DWARF expression stack underflow");
    return 0;
  }
  const auto ret = _entries.back();
  _entries.pop_back();
  return ret;
}

void pepp::bts::detail::ExpressionStack::fail(const char *why) noexcept {
  if (!error) error = why;
}

i64 pepp::bts::detail::ExpressionStack::signed_value(u64 value) const noexcept {
  return static_cast<i64>(bits::sign_extend(value, _address_size));
}

void pepp::bts::detail::ExpressionStack::apply(Operations op, u64 operand) {
  const auto size = _entries.size();
  switch (op) {
  case DW_OP_dup: return apply(DW_OP_pick, 0);
  case DW_OP_over: return apply(DW_OP_pick, 1);
  case DW_OP_pick:
    if (operand >= size) return fail("DWARF expression stack underflow");
    return push(_entries[size - 1 - operand]);
  case DW_OP_drop: pop(); return;
  case DW_OP_swap:
    if (size < 2) return fail("DWARF expression stack underflow");
    return std::swap(_entries[size - 1], _entries[size - 2]);
  case DW_OP_rot:
    if (size < 3) return fail("DWARF expression stack underflow");
    // The top entry moves to third, and the other two move up.
    std::rotate(_entries.end() - 3, _entries.end() - 1, _entries.end());
    return;
  case DW_OP_abs: {
    const auto value = signed_value(pop());
    return push(value < 0 ? -static_cast<u64>(value) : static_cast<u64>(value));
  }
  case DW_OP_neg: return push(-pop());
  case DW_OP_not: return push(~pop());
  case DW_OP_plus_uconst: return push(pop() + operand);
  case DW_OP_and: [[fallthrough]];
  case DW_OP_div: [[fallthrough]];
  case DW_OP_minus: [[fallthrough]];
  case DW_OP_mod: [[fallthrough]];
  case DW_OP_mul: [[fallthrough]];
  case DW_OP_or: [[fallthrough]];
  case DW_OP_plus: [[fallthrough]];
  case DW_OP_shl: [[fallthrough]];
  case DW_OP_shr: [[fallthrough]];
  case DW_OP_shra: [[fallthrough]];
  case DW_OP_xor: [[fallthrough]];
  case DW_OP_eq: [[fallthrough]];
  case DW_OP_ge: [[fallthrough]];
  case DW_OP_gt: [[fallthrough]];
  case DW_OP_le: [[fallthrough]];
  case DW_OP_lt: [[fallthrough]];
  case DW_OP_ne: return binary(op);
  default: return fail("unsupported DWARF expression operation");
  }
}

void pepp::bts::detail::ExpressionStack::binary(Operations op) {
  // lhs is the former second entry, and rhs is the former top.
  const auto rhs = pop(), lhs = pop();
  if (!ok()) return;
  const auto signed_lhs = signed_value(lhs), signed_rhs = signed_value(rhs);
  switch (op) {
  case DW_OP_and: return push(lhs & rhs);
  case DW_OP_div:
    if (rhs == 0) return fail("DWARF expression division by zero");
    // Negate instead of dividing, since the most negative value divided by -1 overflows.
    else if (signed_rhs == -1) return push(-lhs);
    return push(static_cast<u64>(signed_lhs / signed_rhs));
  case DW_OP_minus: return push(lhs - rhs);
  case DW_OP_mod:
    if (rhs == 0) return fail("DWARF expression division by zero");
    // Arithmetic on the generic type is unsigned unless stated otherwise (Section 2.5.1.4).
    return push(lhs % rhs);
  case DW_OP_mul: return push(lhs * rhs);
  case DW_OP_or: return push(lhs | rhs);
  case DW_OP_plus: return push(lhs + rhs);
  case DW_OP_shl: return push(rhs >= 64 ? 0 : lhs << rhs);
  case DW_OP_shr: return push(rhs >= 64 ? 0 : lhs >> rhs);
  case DW_OP_shra: return push(static_cast<u64>(signed_lhs >> std::min<u64>(rhs, 63)));
  case DW_OP_xor: return push(lhs ^ rhs);
  // Compare generic values as signed (Section 2.5.1.5 item 1).
  case DW_OP_eq: return push(lhs == rhs);
  case DW_OP_ge: return push(signed_lhs >= signed_rhs);
  case DW_OP_gt: return push(signed_lhs > signed_rhs);
  case DW_OP_le: return push(signed_lhs <= signed_rhs);
  case DW_OP_lt: return push(signed_lhs < signed_rhs);
  case DW_OP_ne: return push(lhs != rhs);
  default: return fail("unsupported DWARF expression operation");
  }
}
