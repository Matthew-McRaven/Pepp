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
#include <catch.hpp>
#include <string>
#include <vector>

using namespace pepp::bts;

TEST_CASE("DWARF location expressions", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  using enum Operations;
  using enum SimpleLocation::Kind;
  constexpr auto E = ElfEndian::be;
  constexpr u8 address_size = 2;
  const auto op = [](Operations o) { return bits::to_underlying(o); };
  // Operations declares only the ends of the DW_OP_lit<n> range.
  const auto lit = [&](u8 n) { return static_cast<u8>(op(DW_OP_lit0) + n); };
  const auto evaluate = [](std::vector<u8> expression) { return evaluate_location<E>(expression, address_size); };
  const auto implicit_value = [&](std::vector<u8> expression) -> u64 {
    expression.push_back(op(DW_OP_stack_value));
    const auto location = evaluate(expression);
    REQUIRE(location.has_value());
    CHECK(location->kind == implicit);
    return location->value;
  };
  const auto error = [&](std::vector<u8> expression) -> std::string {
    const auto location = evaluate(expression);
    return location ? "" : location.error();
  };

  CHECK(evaluate({})->kind == empty);
  const auto address = evaluate({op(DW_OP_addr), 0x01, 0x02});
  CHECK((address->kind == memory && address->value == 0x0102));

  // The generic type is 16 bits wide, so arithmetic wraps and comparisons see 0xFFFF as -1.
  CHECK(implicit_value({lit(1), op(DW_OP_neg)}) == 0xFFFF);
  CHECK(implicit_value({op(DW_OP_const2u), 0xFF, 0xFF, op(DW_OP_plus_uconst), 0x02}) == 1);
  CHECK(implicit_value({op(DW_OP_consts), 0x7F, op(DW_OP_lit0), op(DW_OP_lt)}) == 1);
  CHECK(implicit_value({op(DW_OP_consts), 0x7C, lit(1), op(DW_OP_shra)}) == 0xFFFE);
  CHECK(implicit_value({lit(7), lit(2), op(DW_OP_mod)}) == 1);
  // rot moves the old top (3) to third, so minus computes 1 - 2.
  CHECK(implicit_value({lit(1), lit(2), lit(3), op(DW_OP_rot), op(DW_OP_minus)}) == 0xFFFF);
  // pick copies the top, swap reorders, and dividing by -1 negates, so this computes (2 - 4) / -1.
  CHECK(implicit_value({lit(2), op(DW_OP_pick), 0x00, op(DW_OP_plus), lit(2), op(DW_OP_swap),
                        op(DW_OP_minus), op(DW_OP_const1s), 0xFF, op(DW_OP_div)}) == 2);
  // The taken branch skips DW_OP_lit5.
  CHECK(implicit_value({lit(1), op(DW_OP_bra), 0x00, 0x01, lit(5), lit(7)}) == 7);

  CHECK(error({op(DW_OP_reg0)}) == "unsupported DWARF expression operation");
  CHECK(error({lit(1), op(DW_OP_plus)}) == "DWARF expression stack underflow");
  CHECK(error({lit(1), op(DW_OP_lit0), op(DW_OP_div)}) == "DWARF expression division by zero");
  CHECK(error({lit(1), op(DW_OP_stack_value), op(DW_OP_nop)}) == "DW_OP_stack_value is not the last operation");
  CHECK(error({op(DW_OP_skip), 0x00, 0x01}) == "branch target lies outside the expression");
  // Branch back to the DW_OP_skip itself.
  CHECK(error({op(DW_OP_skip), 0xFF, 0xFD}) == "expression does not terminate");
  CHECK(error({op(DW_OP_stack_value)}) == "DWARF expression stack underflow");
  CHECK(error({op(DW_OP_const2u), 0x01}) == "unexpected end of data");
  CHECK(evaluate_location<E>(std::vector<u8>{op(DW_OP_lit0)}, 3).error() == "unsupported address_size");
}
