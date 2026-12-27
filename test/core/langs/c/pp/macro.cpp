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
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/macro.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C macro arguments borrow the invocation's unexpanded tokens",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto tokens = lex_text(ctx, "F((x, y),, __COUNTER__, z)", ctx.short_arena());
  REQUIRE(tokens.size() == 13);
  const auto run = std::span<const Token>(tokens).subspan(2, tokens.size() - 3);
  const IdentID params[] = {ctx.idents().intern("a"), ctx.idents().intern("b")};
  Macro macro{.function_like = true, .parameters = params};

  SECTION("a nested argument, an empty argument, and an unsplit variadic tail") {
    macro.va_args_id = id_of(PPIdent::VaArgs);
    const auto args = bind_macro_args(ctx, macro, tokens.front(), run);
    REQUIRE(args.size() == 3);
    CHECK(args[0].ident_id == params[0]);
    CHECK(args[0].unexpanded.data() == run.data());
    CHECK(args[0].unexpanded.size() == 5);
    CHECK(args[1].ident_id == params[1]);
    CHECK(args[1].unexpanded.empty());
    CHECK(args[2].ident_id == macro.va_args_id);
    CHECK(args[2].is_va_args);
    CHECK(args[2].unexpanded.data() == run.subspan(7).data());
    CHECK(args[2].unexpanded.size() == 3);
    for (const auto &arg : args) CHECK_FALSE(arg.expanded);
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("count errors preserve the available fixed arguments") {
    const auto [count, error] = GENERATE(Catch::Generators::table<std::size_t, PPUnaryError>(
        {{5, PPUnaryError::TooFewArguments}, {10, PPUnaryError::TooManyArguments}}));
    CAPTURE(count);
    const auto args = bind_macro_args(ctx, macro, tokens.front(), run.first(count));
    REQUIRE(args.size() == 2);
    CHECK(args[0].unexpanded.size() == 5);
    CHECK(args[1].unexpanded.empty());
    REQUIRE(ctx.error_count() == 1);
    CHECK(ctx.diagnostics().begin()->second.message == to_string(error, "F"));
  }
}
