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
#include "core/langs/c/parse/constant_expression.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include <utility>
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

TranslationUnit parse_source(CompileContext &ctx, std::string source) {
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", std::move(source)));
  return Parser(ctx, pp).parse_translation_unit();
}

} // namespace

TEST_CASE("C parser evaluates integer constant expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(
        ctx,
        "int ca = 1 + 2 * 3, cb = (3 > 2) && (0 || 5), cc = 1 ? 2 : 1 / 0, cd = 0 && 1 / 0, ce = -1u > 0;\n"
        "int cf = (unsigned char)300, cg = sizeof(long) * 2, ch = 7 % 3 << 1, ci = ~0u >> 4, cj = 5 > 3 ? 10 : 20;\n"
        "int ck = 1uwb + 1uwb;\n"
        "int one = 1;\n"
        "int fa = one + 1, fb = 1 / 0, fc = 1 << 40, fd = (int)(~0u >> 1) + 1;\n"
        "int fg = 1 ? one : 2, fh = (1, 2), fi = 1wb + 1wb;\n");
    REQUIRE_FALSE(ctx.has_errors());
    const auto evaluate = [&](std::string_view name) {
      const auto found = std::ranges::find_if(unit.declarations, [&](const Declaration &declaration) {
        return ctx.idents().text(declaration.name) == name;
      });
      REQUIRE(found != unit.declarations.end());
      REQUIRE(found->initializer);
      return evaluate_integer_constant(*found->initializer);
    };
    const auto int_type = TypeRef{ctx.builtin_types().get(IntKind::Int)};
    // Each initializer evaluates to an int. A conditional skips its unselected arm, and '&&' skips its right operand
    // after a zero, because both would divide by zero.
    const std::array<std::pair<std::string_view, u64>, 11> values{{
        {"ca", 7},
        {"cb", 1},
        {"cc", 2},
        {"cd", 0},
        {"ce", 1},
        {"cf", 44},
        {"cg", 2u * layout.long_t.size},
        {"ch", 2},
        {"ci", bits::mask(layout.int_t.size) >> 4},
        {"cj", 10},
        {"ck", 0},
    }};
    for (const auto &[name, value] : values) CHECK(evaluate(name) == IntegerValue{value, int_type});
    // An identifier, a comma and a selected non-constant arm are not constant. Any other failure reports why the
    // operation has no value (e.g., a bit-precise overflow).
    const std::array<std::pair<std::string_view, ParseErrorCode>, 7> failures{{
        {"fa", ParseErrorCode::NotConstant},
        {"fb", ParseErrorCode::ConstantDivisionByZero},
        {"fc", ParseErrorCode::ConstantShiftOutOfRange},
        {"fd", ParseErrorCode::ConstantOverflow},
        {"fg", ParseErrorCode::NotConstant},
        {"fh", ParseErrorCode::NotConstant},
        {"fi", ParseErrorCode::ConstantOverflow},
    }};
    for (const auto &[name, code] : failures) {
      const auto result = evaluate(name);
      REQUIRE_FALSE(result);
      CHECK(result.error().code == code);
    }
  }
}
