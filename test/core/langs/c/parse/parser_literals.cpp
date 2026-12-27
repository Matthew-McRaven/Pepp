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

#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <cstring>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser types floating constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "float fa = 1, fb = (float)1 + -(float)2, fc = ((float)1);\n"
                          "float fg = 1.5f; double dg = .5e1; long double lg = 0x1p-1L; int fi = 2.5 + 1;\n"
                          "int ci = (int)1.5, cj = ((int)2.5); int ck = (float)1.5;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 10);
    const auto &builtins = ctx.builtin_types();
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    // A floating constant takes its type from its suffix. An integer object may be initialized by a floating constant
    // expression.
    const std::array<std::pair<std::string_view, BuiltinKind>, 3> reals{{
        {"fg", BuiltinKind::Float},
        {"dg", BuiltinKind::Double},
        {"lg", BuiltinKind::LongDouble},
    }};
    for (const auto &[name, kind] : reals) {
      CHECK(init(name).type == QualifiedType{builtins.get(kind), {}});
      CHECK(std::holds_alternative<FloatConstant>(init(name).node));
    }
    CHECK(unconverted(init("fi")).type.type == TypeRef{builtins.get(BuiltinKind::Double)});
  }
}

TEST_CASE("C parser types character constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int ch = 'a', c8 = u8'b', c16 = u'c', c32 = U'd', cw = L'e';\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 5);
    const auto &builtins = ctx.builtin_types();
    // A character constant takes its type from its prefix.
    const std::array<std::pair<const BuiltinType *, u64>, 5> characters{{
        {builtins.get(IntKind::Int), 'a'},
        {builtins.char8_type(), 'b'},
        {builtins.char16_type(), 'c'},
        {builtins.char32_type(), 'd'},
        {builtins.wchar_type(), 'e'},
    }};
    for (std::size_t i = 0; i < characters.size(); ++i) {
      const auto &constant = unconverted(initializer_of(unit.declarations[i]));
      CHECK(constant.type.type == TypeRef{characters[i].first});
      CHECK(std::get<IntegerConstant>(constant.node).value == characters[i].second);
    }
  }
}

TEST_CASE("C parser diagnoses invalid numeric constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int fs = 1.5x; double fo = 1e999; int fe = 1.5e+; int big = 99999999999999999999;\n");
  // The parser declares each object before reading its initializer, so an invalid initializer keeps its object.
  REQUIRE(unit.declarations.size() == 4);
  using enum ParseErrorCode;
  // A message quotes a number as written.
  const std::array messages{
      to_string(InvalidFloatSuffix, "x"),
      to_string(FloatOutOfRange, "1e999"),
      to_string(InvalidNumber, "1.5e+"),
      to_string(InvalidNumber, "99999999999999999999"),
  };
  check_messages(ctx, messages);
  // The diagnostic for an invalid suffix covers only the suffix.
  const auto suffix = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == to_string(InvalidFloatSuffix, "x"); });
  REQUIRE(suffix != ctx.diagnostics().end());
  CHECK(suffix->first.span.upper().column - suffix->first.span.lower().column == 1);
}

TEST_CASE("C parser joins adjacent string literals", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  using namespace std::string_literals;
  using namespace std::string_view_literals;
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, R"(#define PRE "x"
unsigned a = sizeof("a" "b"), b = sizeof(PRE "y\0" "z"), c = sizeof("a" L"b" "c"), d = sizeof(u8"" u8"q");
const char *p = "p" "q";
)");
    REQUIRE_FALSE(ctx.has_errors());
    // A reset arena reuses its first chunk, so overwrite that chunk to expose any dangling view.
    ctx.reset_short();
    for (int i = 0; i < 16; ++i) std::memset(ctx.short_arena().allocate(512, 8), 0xAA, 512);

    const auto &builtins = ctx.builtin_types();
    const auto literal = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    // Each unit of a wide literal has the width of wchar_t, with the character in its least significant byte.
    const auto wide = [&](std::string_view text) {
      const std::string padding(layout.int_spec(layout.wchar_type).size - 1u, '\0');
      std::string bytes;
      for (const char c : text) bytes += layout.byte_order == bits::Order::BigEndian ? padding + c : c + padding;
      return bytes;
    };
    const std::array<std::tuple<std::string_view, std::string, LiteralEncoding>, 4> expected{{
        {"a", "ab\0"s, LiteralEncoding::None},
        {"b", "xy\0z\0"s, LiteralEncoding::None},
        {"c", wide("abc\0"sv), LiteralEncoding::Wide},
        {"d", "q\0"s, LiteralEncoding::Utf8},
    }};
    for (const auto &[name, bytes, encoding] : expected) {
      CAPTURE(name);
      const auto &string = literal(name);
      CHECK(std::get<StringLiteral>(string.node).bytes == bytes);
      CHECK(string.category == ValueCategory::LValue);
      const auto *array = std::get<const ArrayType *>(string.type.type);
      CHECK(array->element == QualifiedType{builtins.code_unit_type(encoding), {}});
      CHECK(array->count == bytes.size() / code_unit_size(encoding, layout));
      const auto &query = std::get<SizeQueryExpression>(initializer_of(find_declaration(ctx, unit, name)).node);
      CHECK(query.value == bytes.size());
    }
    // A string literal has a constant address, so it may initialize a pointer. The initializer decays, then adds const.
    const auto &decayed = unconverted(initializer_of(find_declaration(ctx, unit, "p")));
    CHECK(std::get<StringLiteral>(unconverted(decayed).node).bytes == "pq\0"sv);
  }
}

TEST_CASE("C parser rejects mixed string prefixes and unencodable literals",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(pep10_data_layout());
  parse_source(ctx, "unsigned a = sizeof(u\"a\" U\"b\"); unsigned b = sizeof(\"\xC2\" L\"c\");\n");
  using enum ParseErrorCode;
  const std::array messages{to_string(MixedStringPrefixes), to_string(UnconvertibleString)};
  check_messages(ctx, messages);
}
