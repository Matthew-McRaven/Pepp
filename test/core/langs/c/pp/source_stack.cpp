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

#include "core/langs/c/pp/source_stack.hpp"
#include <catch/catch.hpp>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C source stack re-enables the original macro after redefinition",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);
  auto tokens = lex_text(ctx, "F", ctx.short_arena());
  REQUIRE(tokens.size() == 1);
  macros.define(tokens.front(), {});
  Macro *original = macros.find(tokens.front());
  REQUIRE(original);

  Token eof = eof_token();
  sources.push_tokens(std::span(&eof, 1));
  sources.push_expansion(tokens, *original);
  const auto skipped = sources.read();
  CHECK(original->disabled);
  CHECK(skipped.tok->dont_expand());

  macros.define(tokens.front(), {});
  const Macro *replacement = macros.find(tokens.front());
  REQUIRE(replacement);
  REQUIRE(replacement != original);
  CHECK_FALSE(replacement->disabled);
  REQUIRE(sources.read().tok == &eof);
  CHECK_FALSE(original->disabled);
  CHECK(skipped.tok->dont_expand());
}

TEST_CASE("C source stack keeps the position of tokens put back or reinjected",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);

  SECTION("a reinjected hash at the start of a line does not start a directive") {
    const auto file = ctx.sources().find_or_add("main.c");
    REQUIRE(ctx.sources().set_contents(file, "#pragma once\n"));
    sources.open(file);

    const auto hash = sources.read();
    REQUIRE(hash.starts_directive());
    sources.reinject(std::span<const Token>(hash.tok, 1));
    const auto reinjected = sources.read();
    CHECK(reinjected.tok->is_hash_at_bol());
    CHECK_FALSE(reinjected.starts_directive());
  }

  SECTION("lookahead past a list puts the next token back on the file") {
    const auto file = ctx.sources().find_or_add("main.c");
    REQUIRE(ctx.sources().set_contents(file, "first second\n"));
    sources.open(file);
    auto tokens = lex_text(ctx, "replacement", ctx.short_arena());
    sources.push_tokens(tokens);

    REQUIRE(sources.read().tok->text == "replacement");
    REQUIRE(sources.peek()->text == "first");
    const auto input = sources.read();
    REQUIRE(input.is_from_file);
    CHECK(input.tok->text == "first");
    sources.put_back(input);
    CHECK(sources.read().tok->text == "first");
    CHECK(sources.read_file_token()->text == "second");
  }

  SECTION("put_back keeps the final Eof of a list pending") {
    auto outer = lex_text(ctx, "tail", ctx.short_arena());
    sources.push_tokens(outer);
    Token stored = eof_token();
    sources.push_tokens(std::span(&stored, 1));
    const auto eof = sources.read();
    REQUIRE(eof.tok == &stored);
    sources.put_back(eof);
    CHECK(sources.peek() == eof.tok);
    CHECK(sources.read().tok == eof.tok);
    sources.pop_tokens();
    CHECK(sources.read().tok->text == "tail");
  }
}
