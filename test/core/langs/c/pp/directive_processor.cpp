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
#include "core/langs/c/pp/directive_processor.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/source_stack.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C directive processor dispatches supplied lines without an open file",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);
  const auto file = ctx.sources().find_or_add("directives.c");
  int expansions = 0;
  DirectiveProcessor directives(ctx, macros, sources, [&](std::span<const Token> tokens, ExpansionMode mode) {
    ++expansions;
    CHECK(mode == ExpansionMode::Ordinary);
    REQUIRE_FALSE(tokens.empty());
    CHECK(tokens.front().text == "7");
    std::vector<Token> expanded(tokens.begin(), tokens.end());
    expanded.front().text = "12";
    return expanded;
  });
  const auto run = [&](std::string_view text) {
    auto tokens = lex_text(ctx, text, ctx.long_arena());
    REQUIRE_FALSE(tokens.empty());
    for (auto &token : tokens) token.location.file = file;
    return directives.run_directive_line(tokens.front(), std::span(tokens).subspan(1));
  };

  CHECK_FALSE(run("#"));
  CHECK_FALSE(run("#unknown"));
  CHECK_FALSE(run("#define NAME 1"));
  CHECK(macros.contains("NAME"));
  CHECK_FALSE(run("#undef NAME"));
  CHECK_FALSE(macros.contains("NAME"));
  CHECK_FALSE(run("  #undef"));

  CHECK_FALSE(run("# 7 \"mapped.c\" 1"));
  auto next_line = lex_text(ctx, "\nx", ctx.short_arena());
  REQUIRE(next_line.size() == 1);
  auto &next = next_line.front();
  next.location.file = file;
  CHECK(ctx.locations().presumed_line(next) == 12);
  const auto mapped = ctx.sources().find("mapped.c");
  REQUIRE(mapped);
  CHECK(ctx.locations().presumed_file(next) == mapped);

  const auto pragma = run("#pragma pack");
  REQUIRE(pragma);
  REQUIRE(pragma->size() == 3);
  CHECK((*pragma)[0].is_punct(Punct::Hash));
  CHECK((*pragma)[1].is_ident(PPIdent::Pragma));
  CHECK((*pragma)[2].text == "pack");
  CHECK(expansions == 1);

  const auto &diagnostics = ctx.diagnostics();
  REQUIRE(diagnostics.count() == 2);
  auto diagnostic = diagnostics.begin();
  CHECK(diagnostic->second.message == to_string(PPUnaryError::InvalidDirective, "unknown"));
  ++diagnostic;
  CHECK(diagnostic->first.file == file);
  CHECK(diagnostic->first.span.lower() == support::Location(0, 2));
  CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedMacroNameAfterUndef));
}
