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
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/literal_int.hpp"
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"

TEST_CASE("C built-in types preserve identity and target layout", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    const bool is_pep10 = layout.arch == pepp::Architecture::PEP10;
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto &types = ctx.builtin_types();
    const auto *plain_char = types.get(BuiltinKind::Char);
    const auto *signed_char = types.get(IntKind::SChar);
    const auto *unsigned_char = types.get(IntKind::UChar);
    CHECK(plain_char != signed_char);
    CHECK(plain_char != unsigned_char);
    CHECK(signed_char != unsigned_char);
    CHECK(plain_char->spec == PrimitiveSpec{1, 1});
    CHECK(plain_char->is_signed_integer == is_pep10);
    CHECK(signed_char->is_signed_integer);
    CHECK_FALSE(unsigned_char->is_signed_integer);
    CHECK(plain_char->rank == signed_char->rank);
    CHECK(plain_char->rank == unsigned_char->rank);

    const auto *int_type = types.get(IntKind::Int);
    const auto *equal_width_type = types.get(is_pep10 ? IntKind::Short : IntKind::Long);
    CHECK(types.get(BuiltinKind::Int) == int_type);
    CHECK(int_type != equal_width_type);
    CHECK(int_type->spec == (is_pep10 ? PrimitiveSpec{2, 2} : PrimitiveSpec{4, 4}));
    CHECK(int_type->spec == equal_width_type->spec);
    CHECK(int_type->is_signed_integer);
    CHECK(int_type->rank == StandardIntRank::Int);
    CHECK(equal_width_type->rank == (is_pep10 ? StandardIntRank::Short : StandardIntRank::Long));

    CHECK(types.size_type() == types.get(layout.size_type));
    CHECK(types.ptrdiff_type() == types.get(layout.ptrdiff_type));
    CHECK(types.intmax_type() == types.get(layout.intmax_type));
    CHECK(types.uintmax_type() == types.get(layout.uintmax_type));
    CHECK(types.wchar_type() == types.get(layout.wchar_type));
    CHECK(types.char8_type() == types.get(IntKind::UChar));
    CHECK(types.char16_type() == types.get(IntKind::UShort));
    CHECK(types.char32_type() == types.get(is_pep10 ? IntKind::ULong : IntKind::UInt));

    const auto *boolean = types.get(BuiltinKind::Bool);
    CHECK(boolean->spec == layout.bool_t);
    CHECK_FALSE(boolean->is_signed_integer);
    CHECK(boolean->rank == StandardIntRank::Bool);
    CHECK(boolean->rank < plain_char->rank);
    const auto *void_type = types.get(BuiltinKind::Void);
    CHECK(void_type->spec == PrimitiveSpec{0, 0});
    CHECK(void_type->rank == StandardIntRank::None);
    CHECK(types.get(BuiltinKind::Float)->spec == layout.float_t);
    const auto *double_type = types.get(BuiltinKind::Double);
    const auto *long_double = types.get(BuiltinKind::LongDouble);
    CHECK(double_type != long_double);
    CHECK(double_type->spec == layout.double_t);
    CHECK(double_type->rank == StandardIntRank::None);
    CHECK(long_double->spec == layout.ldouble_t);
    CHECK(types.get(BuiltinKind::NullPtr)->spec == layout.ptr_t);

    ctx.reset_short();
    CHECK(ctx.builtin_types().get(IntKind::Int) == int_type);
    ctx.reset();
    const auto &fresh_types = ctx.builtin_types();
    const auto *fresh_int = fresh_types.get(IntKind::Int);
    CHECK(fresh_int->spec == layout.int_t);
    CHECK(ctx.builtin_types().get(IntKind::Int) == fresh_int);
    CHECK(fresh_int->kind == BuiltinKind::Int);
  }
}

TEST_CASE("C integer literals resolve to canonical types", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &types = ctx.builtin_types();
    const auto read_literal = [&](std::string_view spelling) {
      const auto literal = parse_int_literal(spelling, layout, ctx.options());
      REQUIRE(literal);
      return *literal;
    };
    const auto bit_int_type = [&](std::string_view spelling) {
      const auto type = ctx.builtin_types().type_of(read_literal(spelling));
      const auto *bit_int = std::get_if<const BitIntType *>(&type);
      REQUIRE(bit_int);
      return *bit_int;
    };

    const auto standard_kind = layout.arch == pepp::Architecture::PEP10 ? IntKind::Long : IntKind::Int;
    CHECK(types.type_of(read_literal("32768")) == IntegerLiteralType{types.get(standard_kind)});

    const auto *signed_three_bit_type = bit_int_type("3wb");
    const auto *unsigned_two_bit_type = bit_int_type("3uwb");
    CHECK(*signed_three_bit_type == BitIntType{3, false});
    CHECK(*unsigned_two_bit_type == BitIntType{2, true});
    CHECK(bit_int_type("2wb") == signed_three_bit_type);
    CHECK(bit_int_type("7uwb") != signed_three_bit_type);
    CHECK(bit_int_type("7wb") != signed_three_bit_type);
    CHECK(*bit_int_type("9223372036854775807wb") == BitIntType{64, false});

    ctx.reset_short();
    CHECK(bit_int_type("3wb") == signed_three_bit_type);
    ctx.reset();
    CHECK(*bit_int_type("3wb") == BitIntType{3, false});
  }
}

TEST_CASE("C bit-precise integers need a width in range", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  CHECK(make_bit_int(1, true) == BitIntType{1, true});
  CHECK(make_bit_int(0, true) == std::unexpected(BitIntError::TooNarrow));
  CHECK(make_bit_int(2, false) == BitIntType{2, false});
  CHECK(make_bit_int(1, false) == std::unexpected(BitIntError::TooNarrow));
  CHECK(make_bit_int(max_bit_int_width, false) == BitIntType{max_bit_int_width, false});
  CHECK(make_bit_int(max_bit_int_width + 1, true) == std::unexpected(BitIntError::TooWide));
}
