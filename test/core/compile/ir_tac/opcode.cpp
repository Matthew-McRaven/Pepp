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

#include "core/compile/ir_tac/opcode.hpp"
#include <catch/catch.hpp>
#include <stdexcept>
#include "core/compile/ir_tac/operation.hpp"
#include "core/compile/ir_tac/predicate.hpp"

TEST_CASE("IL operation table", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  using namespace pepp::tc::tac;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();
  const auto i32 = DataType{Encoding::Bits, 32};

  // The parser and verifier tests reach the remaining rejections.
  CHECK(accepts_class(Operation{Opcode::Alloc}, ValueClass::I32, rv));
  CHECK(!accepts_class(Operation{Opcode::Alloc}, ValueClass::I32, pep));
  CHECK(!accepts_class(Operation{Opcode::Load, {Encoding::Signed, 16}}, ValueClass::F64, pep));
  CHECK(!accepts_class(Operation{Opcode::Trunc, {Encoding::Bits, 16}}, ValueClass::I16, pep));
  CHECK(!accepts_type(Operation{Opcode::Store}));

  CHECK(!operand_class(OperandConstraint::None, ValueClass::I16, pep, {}));
  CHECK(operand_class(OperandConstraint::Pointer, ValueClass::F64, pep, {}) == ValueClass::I16);
  CHECK(operand_class(OperandConstraint::Typed, ValueClass::I16, pep, i32) == ValueClass::I32);
  CHECK(operand_class(OperandConstraint::Promoted, ValueClass::I16, pep, i32) == ValueClass::I32);
  CHECK(operand_class(OperandConstraint::SameAsResult, ValueClass::F32, pep, {}) == ValueClass::F32);
  CHECK(operand_class(OperandConstraint::SameSizeAsResult, ValueClass::F64, pep, {}) == ValueClass::I64);
  CHECK(operand_class(OperandConstraint::SameSizeAsResult, ValueClass::I32, pep, {}) == ValueClass::F32);
  // Int is the class of int, which depends on the layout.
  CHECK(operand_class(OperandConstraint::Int, ValueClass::I64, pep, {}) == ValueClass::I16);
  CHECK(operand_class(OperandConstraint::Int, ValueClass::I64, rv, {}) == ValueClass::I32);

  CHECK(integer_class(rv, IntKind::LLong) == ValueClass::I64);
  CHECK(!integer_class(rv, IntKind::SChar));

  // A type narrower than int takes the class of int.
  CHECK(promoted_class({Encoding::Signed, 8}, pep) == ValueClass::I16);
  CHECK(promoted_class({Encoding::Signed, 16}, rv) == ValueClass::I32);
  CHECK(!promoted_class({Encoding::Float, 16}, pep));
  CHECK(!promoted_class({}, pep));

  CHECK(applies_to(Predicate::Eq, {Encoding::Float, 64}));
  CHECK(!applies_to(Predicate::Slt, {Encoding::Float, 64}));
  CHECK(!applies_to(Predicate::Eq, {Encoding::Bits, 8}));

  const auto slt = Operation{Opcode::Cmp, Predicate::Slt, i32};
  CHECK(slt.predicate() == Predicate::Slt);
  CHECK(slt.type() == i32);

  CHECK(Operation::alloc(16).alignment() == 16);
  CHECK(Operation::alloc(4) != Operation::alloc(16));
  CHECK(Operation::blit(0x2bcdef).size() == 0x2bcdef);
  CHECK(Operation::blit(0x2bcdef).alignment() == 1);
  CHECK(Operation::blit(12, 4).size() == 12);
  CHECK(Operation::blit(12, 4).alignment() == 4);
  CHECK(Operation::blit(16, 16) == Operation::blit(16, 8));
  CHECK_THROWS_AS(Operation::blit(Operation::max_size + 1), std::logic_error);

  const auto volatile_load = Operation::memory(Opcode::Load, i32, MemFlags::Volatile);
  CHECK(is_volatile(volatile_load));
  CHECK(volatile_load.flags() == MemFlags::Volatile);
  CHECK(volatile_load != Operation{Opcode::Load, i32});
  CHECK(!is_volatile(Operation{Opcode::Load, i32}));
  CHECK(!is_volatile(slt));
}
