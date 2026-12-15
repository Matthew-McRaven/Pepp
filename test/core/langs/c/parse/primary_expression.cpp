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
#include "core/langs/c/parse/primary_expression.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C primary expressions read integer constants and report other tokens",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", "42 1wb 1.5 99999999999999999999 ;"));
  ParserTokens tokens(pp);

  const auto answer = read_primary_expression(tokens, ctx);
  REQUIRE(answer);
  CHECK(answer->kind == ExpressionKind::IntegerConstant);
  CHECK(answer->integer_value == 42);
  CHECK(answer->type == QualifiedType{TypeRef{ctx.builtin_types().get(IntKind::Int)}, {}});
  CHECK(answer->category == ValueCategory::RValue);
  CHECK(answer->site.location.span.lower() == support::Location(0, 0));

  const auto bit_precise = read_primary_expression(tokens, ctx);
  REQUIRE(bit_precise);
  CHECK(bit_precise->type.type == TypeRef{ctx.builtin_types().get(BitIntType{2, false})});

  using enum ParseErrorCode;
  for (const auto *text : {"1.5", "99999999999999999999"}) {
    const auto invalid = read_primary_expression(tokens, ctx);
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error().code == InvalidNumber);
    CHECK(invalid.error().quoted_text == text);
  }
  const auto semicolon = read_primary_expression(tokens, ctx);
  REQUIRE_FALSE(semicolon);
  CHECK(semicolon.error().code == ExpectedExpression);
  CHECK(semicolon.error().prefer_token_diagnostic);
  CHECK(tokens.peek().is_punct(Punct::Semi));

  tokens.advance();
  const auto eof = read_primary_expression(tokens, ctx);
  REQUIRE_FALSE(eof);
  CHECK(eof.error().code == ExpectedExpression);
}
