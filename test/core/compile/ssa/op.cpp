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

#include <catch/catch.hpp>
#include "core/compile/ssa/op.hpp"

TEST_CASE("IL operation table", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;
  const auto pep = c::pep10();
  const auto rv = c::rv32();

  const auto &add = op_info(Op::Add);
  CHECK(add.name == "add");
  CHECK(add.flags.commutative);
  CHECK(add.flags.has_identity);
  CHECK(!add.flags.identity_is_one);
  CHECK(add.second_operand[ValueClass::F32] == OperandKind::F32);

  CHECK(op_info(Op::Rem).first_operand[ValueClass::F64] == OperandKind::Invalid);

  const auto &shl = op_info(Op::Shl);
  CHECK(operand_class(shl.second_operand[ValueClass::I64], pep) == ValueClass::I16);

  const auto &load = op_info(Op::Load);
  CHECK(load.flags.pinned);
  CHECK(load.second_operand[ValueClass::F64] == OperandKind::None);
  CHECK(operand_class(load.first_operand[ValueClass::F64], pep) == ValueClass::I16);

  CHECK(operand_class(op_info(Op::Copy).first_operand[ValueClass::F32], pep) == ValueClass::F32);
}
