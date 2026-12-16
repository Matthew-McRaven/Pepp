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
#include "core/compile/ssa/operation.hpp"
#include "core/compile/ssa/predicate.hpp"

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
  CHECK(add.second_operand == OperandConstraint::SameAsResult);

  CHECK(!accepts_class(Operation{Op::Rem}, ValueClass::F64, pep));

  const auto &shl = op_info(Op::Shl);
  CHECK(operand_class(shl.second_operand, ValueClass::I64, pep, {}) == ValueClass::I16);

  const auto &load = op_info(Op::Load);
  CHECK(load.flags.pinned);
  CHECK(load.second_operand == OperandConstraint::None);
  CHECK(operand_class(load.first_operand, ValueClass::F64, pep, {}) == ValueClass::I16);

  CHECK(operand_class(op_info(Op::Copy).first_operand, ValueClass::F32, pep, {}) == ValueClass::F32);

  // The predicate and data type select the flags of Cmp, and the data type selects the operand class.
  const auto i32 = DataType{Encoding::Bits, 32};
  CHECK(op_info(Op::Cmp).first_operand == OperandConstraint::Typed);
  CHECK(operand_class(OperandConstraint::Typed, ValueClass::I16, pep, i32) == ValueClass::I32);
  CHECK(predicate_name(Predicate::Slt) == "slt");
  const auto cmp = [&](Predicate predicate, DataType type) { return flags(Operation{Op::Cmp, predicate, type}); };
  const auto eq = cmp(Predicate::Eq, i32);
  CHECK(eq.commutative);
  CHECK(eq.has_identity);
  CHECK(!cmp(Predicate::Eq, {Encoding::Bits, 64}).has_identity);
  CHECK(!cmp(Predicate::Slt, {Encoding::Bits, 16}).commutative);
  CHECK(!compare_flags(Predicate::Slt, {Encoding::Float, 64}));
  CHECK(!compare_flags(Predicate::Eq, {Encoding::Bits, 8}));
  const auto slt = Operation{Op::Cmp, Predicate::Slt, i32};
  CHECK(slt.predicate() == Predicate::Slt);
  CHECK(slt.type() == i32);
  CHECK(flags(Operation{Op::Add}).commutative);

  const auto &store = op_info(Op::Store);
  CHECK(store.flags.pinned);
  CHECK(store.second_operand == OperandConstraint::Pointer);
  CHECK(operand_class(store.first_operand, ValueClass::I16, pep, {Encoding::Bits, 8}) == ValueClass::I16);
  CHECK(operand_class(store.first_operand, ValueClass::I16, pep, {Encoding::Float, 64}) == ValueClass::F64);
  CHECK(operand_class(OperandConstraint::Promoted, ValueClass::I16, pep, {Encoding::Bits, 32}) == ValueClass::I32);
  CHECK(!operand_class(OperandConstraint::Promoted, ValueClass::I16, pep, {Encoding::Float, 16}));
  CHECK(!operand_class(OperandConstraint::Promoted, ValueClass::I16, pep, {}));
  CHECK(accepts_class(Operation{Op::Store, {Encoding::Bits, 32}}, ValueClass::I16, pep));
  CHECK(!accepts_class(Operation{Op::Store, {Encoding::Bits, 32}}, ValueClass::I32, pep));
  CHECK(accepts_class(Operation{Op::Load}, ValueClass::F32, pep));
  CHECK(!accepts_class(Operation{Op::Load, {Encoding::Signed, 32}}, ValueClass::I16, pep));
  CHECK(accepts_class(Operation{Op::Load, {Encoding::Signed, 32}}, ValueClass::I64, pep));
  CHECK(!accepts_class(Operation{Op::Load, {Encoding::Signed, 16}}, ValueClass::F64, pep));

  const auto ext = [&](Encoding encoding, u8 bits, ValueClass cls) {
    return accepts_class(Operation{Op::Ext, {encoding, bits}}, cls, pep);
  };
  CHECK(ext(Encoding::Signed, 8, ValueClass::I16));
  CHECK(!ext(Encoding::Signed, 16, ValueClass::I16));
  CHECK(ext(Encoding::Float, 32, ValueClass::F64));
  CHECK(!ext(Encoding::Float, 32, ValueClass::I64));
  CHECK(accepts_type(Operation{Op::Ext, {Encoding::Signed, 8}}));
  CHECK(!accepts_type(Operation{Op::Ext, {Encoding::Bits, 8}}));
  CHECK(!accepts_type(Operation{Op::Store}));
  CHECK(accepts_type(Operation{Op::Load}));
  CHECK(!accepts_type(Operation{Op::Add, {Encoding::Bits, 32}}));
  CHECK(!accepts_type(Operation{Op::Load, {Encoding::Float, 32}}));
  CHECK(accepts_class(Operation{Op::Trunc, {Encoding::Float, 64}}, ValueClass::F32, pep));
  CHECK(!accepts_class(Operation{Op::Trunc, {Encoding::Float, 64}}, ValueClass::F64, pep));
}

TEST_CASE("IL conversion operations", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;
  const auto pep = c::pep10();

  // A conversion's data type gives the class of its operand, and the instruction's class gives the class of its result.
  const auto itof = Operation{Op::Itof, {Encoding::Unsigned, 16}};
  CHECK(accepts_class(itof, ValueClass::F32, pep));
  CHECK(!accepts_class(itof, ValueClass::I32, pep));
  CHECK(operand_class(op_info(Op::Itof).first_operand, ValueClass::F64, pep, itof.type()) == ValueClass::I16);
  CHECK(itof.type() == DataType{Encoding::Unsigned, 16});
  CHECK(!accepts_type(Operation{Op::Itof, {Encoding::Float, 32}}));
  const auto ftosi = Operation{Op::Ftosi, {Encoding::Float, 64}};
  CHECK(accepts_class(ftosi, ValueClass::I16, pep));
  CHECK(!accepts_class(ftosi, ValueClass::F64, pep));
  CHECK(operand_class(op_info(Op::Ftosi).first_operand, ValueClass::I64, pep, ftosi.type()) == ValueClass::F64);

  const auto &bitcast = op_info(Op::Bitcast);
  CHECK(accepts_type(Operation{Op::Bitcast}));
  CHECK(!accepts_type(Operation{Op::Bitcast, {Encoding::Bits, 32}}));
  CHECK(!accepts_class(Operation{Op::Bitcast}, ValueClass::I16, pep));
  CHECK(operand_class(bitcast.first_operand, ValueClass::F64, pep, {}) == ValueClass::I64);
  CHECK(operand_class(bitcast.first_operand, ValueClass::I32, pep, {}) == ValueClass::F32);
}

TEST_CASE("IL allocation and variadic operations", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;
  const auto pep = c::pep10();
  const auto rv = c::rv32();

  // Alloc yields the pointer class of the layout.
  CHECK(accepts_class(Operation{Op::Alloc}, ValueClass::I16, pep));
  CHECK(!accepts_class(Operation{Op::Alloc}, ValueClass::I32, pep));
  CHECK(accepts_class(Operation{Op::Alloc}, ValueClass::I32, rv));
  CHECK(!accepts_class(Operation{Op::Alloc}, ValueClass::F32, rv));
  CHECK(Operation::alloc(16).alignment() == 16);
  CHECK(Operation::alloc(4) != Operation::alloc(16));

  CHECK(accepts_class(Operation{Op::Vaarg}, ValueClass::F64, pep));
  CHECK(accepts_class(Operation{Op::Vastart}, ValueClass::I16, pep));
  CHECK(!accepts_class(Operation{Op::Vastart}, ValueClass::I32, pep));

  CHECK(!accepts_class(Operation{Op::Dbgloc}, ValueClass::I32, pep));
  CHECK(operand_class(op_info(Op::Dbgloc).second_operand, ValueClass::I16, pep, {}) == ValueClass::I32);
}

TEST_CASE("IL parameter, argument and call operations", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;
  const auto pep = c::pep10();

  const auto par = Operation{Op::Par, {Encoding::Signed, 16}};
  CHECK(accepts_class(par, ValueClass::I32, pep));
  CHECK(!accepts_class(par, ValueClass::F32, pep));
  CHECK(accepts_class(Operation{Op::Par}, ValueClass::F64, pep));
  CHECK(!accepts_type(Operation{Op::Par, {Encoding::Bits, 32}}));
  CHECK(!accepts_class(Operation{Op::Parc}, ValueClass::I32, pep));

  const auto &arg = op_info(Op::Arg);
  CHECK(arg.first_operand == OperandConstraint::Promoted);

  CHECK(accepts_class(Operation{Op::Call}, ValueClass::F32, pep));
  CHECK(operand_class(op_info(Op::Call).first_operand, ValueClass::F32, pep, {}) == ValueClass::I16);
}
