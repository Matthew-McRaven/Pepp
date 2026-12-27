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
#include "core/langs/c/types/integer_value.hpp"
#include <catch/catch.hpp>
#include <cmath>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/mask.hpp"

TEST_CASE("C integer values follow C semantics for each type", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using namespace pepp::tc::expr;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &builtins = ctx.builtin_types();
    const TypeRef int_type = builtins.get(IntKind::Int), uint_type = builtins.get(IntKind::UInt);
    const u8 size = layout.int_t.size;
    const u64 uint_max = bits::mask(size), int_min = bits::max_signed(size) + 1;
    // A negative int's pattern is 2^width minus its magnitude.
    const auto negative = [&](u64 magnitude) { return IntegerValue{(uint_max + 1 - magnitude) & uint_max, int_type}; };
    const auto number = [&](u64 value) { return IntegerValue{value, int_type}; };

    // Unsigned negation wraps, and signed negation of the minimum overflows.
    CHECK(apply_unary(UnaryOp::Minus, {1, uint_type}, uint_type) == IntegerValue{uint_max, uint_type});
    CHECK(apply_unary(UnaryOp::Minus, {int_min, int_type}, int_type) == std::unexpected(IntegerError::Overflow));
    CHECK(apply_unary(UnaryOp::BitNot, {0, uint_type}, uint_type) == IntegerValue{uint_max, uint_type});
    CHECK(apply_unary(UnaryOp::LogicalNot, {uint_max, uint_type}, int_type) == number(0));
    // Signed arithmetic must stay in range, and unsigned arithmetic wraps.
    CHECK(apply_binary(BinaryOp::Add, number(int_min - 1), number(1), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::Subtract, number(int_min), number(1), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::Multiply, number(int_min - 1), number(2), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::Add, {uint_max, uint_type}, {1, uint_type}, uint_type) == IntegerValue{0, uint_type});
    // Division rejects zero and the unrepresentable quotient, and truncates toward zero.
    CHECK(apply_binary(BinaryOp::Divide, number(1), number(0), int_type) ==
          std::unexpected(IntegerError::DivisionByZero));
    CHECK(apply_binary(BinaryOp::Modulo, number(int_min), negative(1), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::Divide, negative(7), number(2), int_type) == negative(3));
    CHECK(apply_binary(BinaryOp::Modulo, negative(7), number(2), int_type) == negative(1));
    // A shift count must be in range. A signed left shift needs a nonnegative operand and a representable result.
    CHECK(apply_binary(BinaryOp::ShiftLeft, number(1), number(8u * size), int_type) ==
          std::unexpected(IntegerError::ShiftOutOfRange));
    CHECK(apply_binary(BinaryOp::ShiftLeft, number(1), negative(1), int_type) ==
          std::unexpected(IntegerError::ShiftOutOfRange));
    CHECK(apply_binary(BinaryOp::ShiftLeft, number(1), number(8u * size - 1), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::ShiftLeft, negative(1), number(1), int_type) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::ShiftLeft, {1, uint_type}, number(8u * size - 1), uint_type) ==
          IntegerValue{int_min, uint_type});
    CHECK(apply_binary(BinaryOp::ShiftRight, negative(4), number(1), int_type) == negative(2));
    // Signedness selects the comparison.
    CHECK(apply_binary(BinaryOp::Less, negative(1), number(0), int_type) == number(1));
    CHECK(apply_binary(BinaryOp::Less, {uint_max, uint_type}, {0, uint_type}, int_type) == number(0));
    // Only a signed type has negative values.
    CHECK(is_negative(negative(1)));
    CHECK_FALSE(is_negative({uint_max, uint_type}));
    // A bit-precise integer wraps at its own width, and conversion to _Bool tests for nonzero.
    const TypeRef signed_bits = builtins.get(BitIntType{3, false}), unsigned_bits = builtins.get(BitIntType{3, true});
    CHECK(apply_binary(BinaryOp::Add, {3, signed_bits}, {1, signed_bits}, signed_bits) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(apply_binary(BinaryOp::Add, {7, unsigned_bits}, {1, unsigned_bits}, unsigned_bits) ==
          IntegerValue{0, unsigned_bits});
    CHECK(convert_integer({5, signed_bits}, int_type) == negative(3));
    CHECK(convert_integer(negative(1), unsigned_bits) == IntegerValue{7, unsigned_bits});
    CHECK(convert_integer(number(300), builtins.get(IntKind::UChar)) == IntegerValue{44, builtins.get(IntKind::UChar)});
    CHECK(convert_integer(number(256), builtins.get(BuiltinKind::Bool)) ==
          IntegerValue{1, builtins.get(BuiltinKind::Bool)});
    // Conversion from a floating value truncates toward zero and rejects an integral part outside the target.
    const TypeRef bool_type = builtins.get(BuiltinKind::Bool);
    const double int_limit = std::ldexp(1.0, 8 * size - 1);
    CHECK(convert_floating(-2.9, int_type) == negative(2));
    CHECK(convert_floating(-int_limit, int_type) == IntegerValue{int_min, int_type});
    CHECK(convert_floating(int_limit, int_type) == std::unexpected(IntegerError::Overflow));
    CHECK(convert_floating(-int_limit - 1.0, int_type) == std::unexpected(IntegerError::Overflow));
    CHECK(convert_floating(std::nan(""), int_type) == std::unexpected(IntegerError::Overflow));
    CHECK(convert_floating(-0.5, uint_type) == IntegerValue{0, uint_type});
    CHECK(convert_floating(-1.0, uint_type) == std::unexpected(IntegerError::Overflow));
    CHECK(convert_floating(std::ldexp(1.0, 64), builtins.get(IntKind::ULLong)) ==
          std::unexpected(IntegerError::Overflow));
    CHECK(convert_floating(0.5, bool_type) == IntegerValue{1, bool_type});
    CHECK(convert_floating(0.0, bool_type) == IntegerValue{0, bool_type});
  }
}
