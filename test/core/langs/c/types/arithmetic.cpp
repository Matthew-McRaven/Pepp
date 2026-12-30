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

#include <array>
#include <catch/catch.hpp>
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"

TEST_CASE("C integer promotions use the target int range",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &builtins = ctx.builtin_types();
    const auto *int_type = builtins.get(IntKind::Int);
    const auto *promoted_ushort_type =
        builtins.get(layout.arch == pepp::Architecture::PEP10 ? IntKind::UInt : IntKind::Int);
    CHECK(integer_promotion(builtins.get(IntKind::UShort), builtins) == TypeRef{promoted_ushort_type});
    CHECK(integer_promotion(builtins.get(IntKind::Short), builtins) == TypeRef{int_type});
    CHECK(integer_promotion(builtins.get(BuiltinKind::Char), builtins) == TypeRef{int_type});
    CHECK(integer_promotion(builtins.get(BuiltinKind::Bool), builtins) == TypeRef{int_type});
    CHECK(integer_promotion(builtins.get(IntKind::Long), builtins) == TypeRef{builtins.get(IntKind::Long)});

    const auto *bit_int = builtins.get(BitIntType{3, false});
    CHECK(integer_promotion(bit_int, builtins) == TypeRef{bit_int});
    CHECK_FALSE(integer_promotion(builtins.get(BuiltinKind::Float), builtins));

    CHECK(has_rank_at_most_int(builtins.get(BuiltinKind::Bool)));
    CHECK(has_rank_at_most_int(builtins.get(IntKind::Short)));
    CHECK(has_rank_at_most_int(builtins.get(IntKind::UInt)));
    CHECK_FALSE(has_rank_at_most_int(builtins.get(IntKind::Long)));
    CHECK_FALSE(has_rank_at_most_int(bit_int));
    CHECK_FALSE(integer_promotion(TypeRef{}, builtins));

    // A complete enumeration promotes like its underlying type. An incomplete enumeration is not an integer.
    auto *enumeration = ctx.types().make_enum({}, nullptr);
    CHECK_FALSE(integer_promotion(enumeration, builtins));
    ctx.types().define_enum(*enumeration, builtins.get(IntKind::UInt), std::array{Enumerator{{}, 1}});
    CHECK(integer_promotion(enumeration, builtins) == TypeRef{builtins.get(IntKind::UInt)});
    // A pointer converts to an enumeration with the fixed underlying type _Bool.
    auto *flag = ctx.types().make_enum({}, builtins.get(BuiltinKind::Bool));
    CHECK(flag->has_fixed_underlying_type());
    CHECK(can_assign(flag, ctx.types().pointer_to({int_type, {}}), ctx.types(), builtins));

    // The width decides whether a bit-field promotes, unless its type is bit-precise.
    const auto int_width = static_cast<u16>(8 * layout.int_t.size);
    const auto *ullong_type = builtins.get(IntKind::ULLong);
    CHECK(bit_field_promotion(ullong_type, int_width - 1, builtins) == TypeRef{int_type});
    CHECK(bit_field_promotion(ullong_type, int_width, builtins) == TypeRef{builtins.get(IntKind::UInt)});
    CHECK(bit_field_promotion(ullong_type, int_width + 1, builtins) == TypeRef{ullong_type});
    CHECK(bit_field_promotion(bit_int, 2, builtins) == TypeRef{bit_int});

    // The default argument promotions convert float to double, promote integers, and leave other types alone.
    const auto *double_type = builtins.get(BuiltinKind::Double);
    CHECK(default_argument_promotion(builtins.get(BuiltinKind::Float), builtins) == TypeRef{double_type});
    CHECK(default_argument_promotion(builtins.get(IntKind::UShort), builtins) == TypeRef{promoted_ushort_type});
    CHECK(default_argument_promotion(double_type, builtins) == TypeRef{double_type});
  }
}

TEST_CASE("C usual arithmetic conversions use rank and representability",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &builtins = ctx.builtin_types();
    const auto check_common_type = [&](TypeRef lhs, TypeRef rhs, TypeRef expected_type) {
      CHECK(common_real_type(lhs, rhs, builtins) == expected_type);
      CHECK(common_real_type(rhs, lhs, builtins) == expected_type);
    };

    const auto *int_type = builtins.get(IntKind::Int);
    const auto *uint_type = builtins.get(IntKind::UInt);
    const auto *long_type = builtins.get(IntKind::Long);
    const auto *ulong_type = builtins.get(IntKind::ULong);
    check_common_type(int_type, long_type, long_type);
    check_common_type(int_type, uint_type, uint_type);
    auto *enumeration = ctx.types().make_enum({}, nullptr);
    ctx.types().define_enum(*enumeration, builtins.get(IntKind::UInt), std::array{Enumerator{{}, 1}});
    check_common_type(enumeration, int_type, uint_type);
    check_common_type(uint_type, long_type, layout.arch == pepp::Architecture::PEP10 ? long_type : ulong_type);

    const auto *narrow_bit_int = builtins.get(BitIntType{3, true});
    const auto *equal_width_bit_int = builtins.get(BitIntType{static_cast<u16>(layout.int_t.size * 8), true});
    const auto *wide_bit_int = builtins.get(BitIntType{65, false});
    check_common_type(narrow_bit_int, int_type, int_type);
    check_common_type(equal_width_bit_int, int_type, uint_type);
    check_common_type(narrow_bit_int, equal_width_bit_int, equal_width_bit_int);
    check_common_type(wide_bit_int, builtins.get(IntKind::ULLong), wide_bit_int);

    // The expected names are GCC's.
    const auto add_typedef = [&](std::string_view name, TypeRef type) {
      return ctx.types().make_typedef(ctx.idents().intern(name), {type, {}}, {}).type;
    };
    const auto check_name = [&](TypeRef lhs, TypeRef rhs, TypeRef expected_type) {
      CHECK(common_real_type(lhs, rhs, builtins)->address() == expected_type.address());
    };
    const auto word = add_typedef("word", uint_type), size = add_typedef("size", uint_type),
               index = add_typedef("index", int_type);
    check_name(word, int_type, word);
    check_name(word, size, word);
    check_name(int_type, index, index);
    check_name(index, int_type, int_type);
    const auto offset = add_typedef("offset", long_type), real = add_typedef("real", builtins.get(BuiltinKind::Double));
    check_name(offset, offset, offset);
    // On RV32, int is as wide as long.
    check_name(offset, int_type, layout.arch == pepp::Architecture::PEP10 ? offset : TypeRef{long_type});
    check_name(real, word, real);
    check_name(real, builtins.get(BuiltinKind::Double), builtins.get(BuiltinKind::Double));
    CHECK(conditional_result_type(word, word, size, ctx.types(), builtins)->address() == TypeRef{uint_type}.address());
    const auto word_pointer = add_typedef("word_pointer", ctx.types().pointer_to({word, {}}));
    CHECK(conditional_result_type(word, word_pointer, word_pointer, ctx.types(), builtins)->address() ==
          word_pointer.address());
    const auto callback = add_typedef("callback", *ctx.types().function_of({int_type, {}}, {}, Prototype::Fixed));
    CHECK(ctx.types().decayed_type(callback)->address() == TypeRef{ctx.types().pointer_to({callback, {}})}.address());
    CHECK(bit_field_promotion(index, 3, builtins).address() == TypeRef{int_type}.address());

    const auto *float_type = builtins.get(BuiltinKind::Float);
    const auto *double_type = builtins.get(BuiltinKind::Double);
    const auto *long_double_type = builtins.get(BuiltinKind::LongDouble);
    check_common_type(int_type, float_type, float_type);
    check_common_type(float_type, double_type, double_type);
    check_common_type(double_type, long_double_type, long_double_type);
    CHECK_FALSE(common_real_type(builtins.get(BuiltinKind::Void), float_type, builtins));
    CHECK_FALSE(common_real_type(TypeRef{}, float_type, builtins));
    const auto pointer = TypeRef{ctx.types().pointer_to({int_type, {}})};
    CHECK_FALSE(common_real_type(int_type, pointer, builtins));
    // A cast converts arithmetic to arithmetic, or anything to void.
    CHECK(can_cast(float_type, int_type));
    CHECK(can_cast(builtins.get(BuiltinKind::Void), pointer));
    CHECK_FALSE(can_cast(int_type, builtins.get(BuiltinKind::Void)));
    const auto void_pointer = TypeRef{ctx.types().pointer_to({builtins.get(BuiltinKind::Void), {}})};
    CHECK(can_cast(void_pointer, pointer));
    CHECK(can_cast(int_type, pointer));
    CHECK(can_cast(pointer, builtins.get(BuiltinKind::Bool)));
    // A cast never converts a pointer to or from a floating type.
    CHECK_FALSE(can_cast(float_type, pointer));
    CHECK_FALSE(can_cast(pointer, float_type));

    // A shift promotes each operand. A comparison converts both to a common type and yields int. A logical operator
    // converts neither. % rejects floating operands.
    using enum pepp::tc::expr::BinaryOp;
    const auto check_operands = [&](pepp::tc::expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeRef converted_lhs,
                                    TypeRef converted_rhs, TypeRef result) {
      const auto types = binary_operand_types(op, lhs, rhs, ctx.types(), builtins);
      REQUIRE(types);
      CHECK(types->lhs == converted_lhs);
      CHECK(types->rhs == converted_rhs);
      CHECK(types->result == result);
    };
    check_operands(Add, int_type, long_type, long_type, long_type, long_type);
    check_operands(Less, int_type, uint_type, uint_type, uint_type, int_type);
    check_operands(ShiftLeft, builtins.get(IntKind::Short), long_type, int_type, long_type, int_type);
    check_operands(LogicalAnd, long_type, double_type, long_type, double_type, int_type);
    check_operands(Modulo, int_type, long_type, long_type, long_type, long_type);
    CHECK_FALSE(binary_operand_types(Modulo, int_type, float_type, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(ShiftLeft, float_type, int_type, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Add, TypeRef{}, int_type, ctx.types(), builtins));
    CHECK_FALSE(is_void(TypeRef{}));
    // '+' and '-' take a pointer to a complete object type and an integer. The integer promotes, the result is the
    // pointer, and only '+' accepts the integer on the left.
    check_operands(Add, pointer, builtins.get(IntKind::Short), pointer, int_type, pointer);
    check_operands(Add, long_type, pointer, long_type, pointer, pointer);
    check_operands(Subtract, pointer, long_type, pointer, long_type, pointer);
    CHECK_FALSE(binary_operand_types(Subtract, int_type, pointer, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Add, pointer, pointer, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Add, pointer, float_type, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Add, void_pointer, int_type, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Multiply, pointer, int_type, ctx.types(), builtins));
    // '-' of two pointers to compatible complete object types yields ptrdiff_t, whatever their qualifiers.
    const auto ptrdiff = TypeRef{builtins.ptrdiff_type()};
    const auto const_pointer = TypeRef{ctx.types().pointer_to({int_type, {.is_const = true}})};
    check_operands(Subtract, pointer, const_pointer, pointer, const_pointer, ptrdiff);
    const auto to_unbound = TypeRef{ctx.types().pointer_to({*ctx.types().array_of({int_type, {}}, std::nullopt), {}})};
    CHECK_FALSE(binary_operand_types(Subtract, to_unbound, to_unbound, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Subtract, pointer, TypeRef{ctx.types().pointer_to({long_type, {}})}, ctx.types(),
                                     builtins));
    CHECK_FALSE(binary_operand_types(Subtract, void_pointer, void_pointer, ctx.types(), builtins));
    // An enumeration is compatible with its underlying type (C23 6.7.2.2p2, p15), here unsigned int and not int.
    const auto enum_pointer = TypeRef{ctx.types().pointer_to({enumeration, {}})};
    const auto uint_pointer = TypeRef{ctx.types().pointer_to({uint_type, {}})};
    check_operands(Subtract, enum_pointer, uint_pointer, enum_pointer, uint_pointer, ptrdiff);
    CHECK_FALSE(binary_operand_types(Subtract, enum_pointer, pointer, ctx.types(), builtins));
    // A compound assignment accepts a pointer on the left only for '+=' and '-=', and rejects a pointer on the right.
    const auto pointer_sum = compound_assignment_types(Add, pointer, long_type, ctx.types(), builtins);
    REQUIRE(pointer_sum);
    CHECK(pointer_sum->result == pointer);
    CHECK(compound_assignment_types(Add, long_type, double_type, ctx.types(), builtins));
    CHECK_FALSE(compound_assignment_types(Add, long_type, pointer, ctx.types(), builtins));
    CHECK_FALSE(compound_assignment_types(Multiply, pointer, long_type, ctx.types(), builtins));
    CHECK_FALSE(compound_assignment_types(Subtract, pointer, pointer, ctx.types(), builtins));
    // A comparison takes two pointers to compatible types and yields int. A relational operator rejects function
    // pointers. An equality operator also takes a pointer to an object with a pointer to void, and converts the former.
    // '&&' and '||' take any scalar operands.
    const auto function = ctx.types().function_of({int_type, {}}, {}, Prototype::Fixed);
    REQUIRE(function);
    const auto function_pointer = TypeRef{ctx.types().pointer_to({*function, {}})};
    check_operands(Less, pointer, const_pointer, pointer, const_pointer, int_type);
    check_operands(Equal, function_pointer, function_pointer, function_pointer, function_pointer, int_type);
    check_operands(Equal, pointer, void_pointer, void_pointer, void_pointer, int_type);
    check_operands(NotEqual, void_pointer, pointer, void_pointer, void_pointer, int_type);
    check_operands(LogicalAnd, pointer, long_type, pointer, long_type, int_type);
    CHECK_FALSE(binary_operand_types(Less, function_pointer, function_pointer, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Less, pointer, void_pointer, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Equal, function_pointer, void_pointer, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(Equal, pointer, int_type, ctx.types(), builtins));
    CHECK_FALSE(binary_operand_types(LogicalOr, pointer, builtins.get(BuiltinKind::Void), ctx.types(), builtins));
    // Assignment converts a pointer to a pointer with a compatible or void pointee if the target pointee has every
    // qualifier of the source pointee. Among non-pointer targets, only _Bool takes a pointer.
    const auto long_pointer = TypeRef{ctx.types().pointer_to({long_type, {}})};
    CHECK(can_assign(long_type, int_type, ctx.types(), builtins));
    CHECK(can_assign(function_pointer, function_pointer, ctx.types(), builtins));
    CHECK(can_assign(const_pointer, pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(void_pointer, const_pointer, ctx.types(), builtins));
    CHECK(can_assign(void_pointer, pointer, ctx.types(), builtins));
    CHECK(can_assign(pointer, void_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(pointer, const_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(pointer, long_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(void_pointer, function_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(int_type, pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(pointer, int_type, ctx.types(), builtins));
    CHECK(can_assign(builtins.get(BuiltinKind::Bool), pointer, ctx.types(), builtins));
    // Unary '+' and '-' promote an integer, '~' rejects a float, and '!' converts nothing.
    const auto unary = [&](pepp::tc::expr::UnaryOp op, TypeRef operand) {
      return unary_operand_types(op, operand, builtins);
    };
    using enum pepp::tc::expr::UnaryOp;
    CHECK(unary(Minus, builtins.get(IntKind::Short))->result == TypeRef{int_type});
    CHECK(unary(Plus, float_type)->result == TypeRef{float_type});
    CHECK(unary(LogicalNot, long_type)->operand == TypeRef{long_type});
    CHECK(unary(LogicalNot, long_type)->result == TypeRef{int_type});
    CHECK_FALSE(unary(BitNot, float_type));
    CHECK(unary(LogicalNot, pointer)->result == TypeRef{int_type});
    CHECK_FALSE(unary(Minus, pointer));
    // A conditional converts its second and third operands to their common type, or to void if both are void. It
    // rejects a non-scalar condition, and an arithmetic operand paired with a void or a pointer.
    CHECK(conditional_result_type(int_type, int_type, long_type, ctx.types(), builtins) == TypeRef{long_type});
    CHECK(conditional_result_type(pointer, int_type, int_type, ctx.types(), builtins) == TypeRef{int_type});
    CHECK(conditional_result_type(builtins.get(BuiltinKind::Void), int_type, int_type, ctx.types(), builtins).error() ==
          ConditionalError::Condition);
    CHECK(conditional_result_type(int_type, pointer, int_type, ctx.types(), builtins).error() ==
          ConditionalError::Operands);
    CHECK(conditional_result_type(int_type, builtins.get(BuiltinKind::Void), builtins.get(BuiltinKind::Void),
                                  ctx.types(), builtins) == TypeRef{builtins.get(BuiltinKind::Void)});
    CHECK(conditional_result_type(int_type, builtins.get(BuiltinKind::Void), int_type, ctx.types(), builtins).error() ==
          ConditionalError::Operands);
    // Pointer operands yield a pointer to the composite type or void, qualified with both pointees' qualifiers.
    const auto conditional = [&](TypeRef when_true, TypeRef when_false) {
      return conditional_result_type(int_type, when_true, when_false, ctx.types(), builtins);
    };
    const auto const_void_pointer =
        TypeRef{ctx.types().pointer_to({builtins.get(BuiltinKind::Void), {.is_const = true}})};
    const auto volatile_pointer = TypeRef{ctx.types().pointer_to({int_type, {.is_volatile = true}})};
    const auto const_volatile_pointer =
        TypeRef{ctx.types().pointer_to({int_type, {.is_const = true, .is_volatile = true}})};
    CHECK(conditional(pointer, pointer) == pointer);
    CHECK(conditional(volatile_pointer, const_pointer) == const_volatile_pointer);
    CHECK(conditional(pointer, const_void_pointer) == const_void_pointer);
    CHECK(conditional(function_pointer, function_pointer) == function_pointer);
    CHECK(conditional(pointer, long_pointer).error() == ConditionalError::Operands);
    CHECK(conditional(void_pointer, function_pointer).error() == ConditionalError::Operands);
    // An array has the qualifiers of its element.
    const auto pointer_to_array = [&](TypeQualifiers qualifiers) {
      return TypeRef{ctx.types().pointer_to({*ctx.types().array_of({int_type, qualifiers}, 3), {}})};
    };
    const auto array_pointer = pointer_to_array({}), const_array_pointer = pointer_to_array({.is_const = true});
    CHECK(can_assign(const_array_pointer, array_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(array_pointer, const_array_pointer, ctx.types(), builtins));
    CHECK_FALSE(can_assign(void_pointer, const_array_pointer, ctx.types(), builtins));
    CHECK(conditional(array_pointer, const_array_pointer) == const_array_pointer);
    CHECK(conditional(void_pointer, const_array_pointer) == const_void_pointer);
    check_operands(Subtract, array_pointer, const_array_pointer, array_pointer, const_array_pointer,
                   builtins.ptrdiff_type());
    check_operands(Equal, array_pointer, const_array_pointer, array_pointer, const_array_pointer, int_type);
    // Assignment and '?:' accept two operands of one record, but not of two records.
    const auto record = TypeRef{ctx.types().make_record(StructOrUnion::Struct, {})};
    const auto other_record = TypeRef{ctx.types().make_record(StructOrUnion::Struct, {})};
    CHECK(can_assign(record, record, ctx.types(), builtins));
    CHECK_FALSE(can_assign(record, other_record, ctx.types(), builtins));
    CHECK(conditional(record, record) == record);
    CHECK(conditional(record, other_record).error() == ConditionalError::Operands);
    CHECK(is_arithmetic(float_type));
    CHECK_FALSE(is_arithmetic(pointer));
    CHECK(is_scalar(pointer));
  }
}
