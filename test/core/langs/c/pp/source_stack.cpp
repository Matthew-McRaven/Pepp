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
#include "core/langs/c/pp/invocation.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/pragma.hpp"
#include "core/langs/c/pp/source_stack.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C source stack re-enables the original macro after redefinition",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);
  auto tokens = lex_text(ctx, "F", ctx.short_arena());
  REQUIRE(tokens.size() == 1);
  macros.add(tokens.front(), {});
  Macro *original = macros.find(tokens.front());
  REQUIRE(original);

  sources.begin_bounded({});
  sources.push_expansion(tokens, *original);
  const auto skipped = sources.read();
  CHECK(original->disabled);
  CHECK(skipped.tok->dont_expand());

  macros.add(tokens.front(), {});
  const Macro *replacement = macros.find(tokens.front());
  REQUIRE(replacement);
  REQUIRE(replacement != original);
  CHECK_FALSE(replacement->disabled);
  REQUIRE(sources.read().origin == SourceStack::TokenOrigin::BoundedEof);
  CHECK_FALSE(original->disabled);
  CHECK(skipped.tok->dont_expand());
  sources.finish_bounded();
}

TEST_CASE("C source stack bounds lookahead and operand recovery",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);

  SECTION("replay treats a line-start hash as ordinary input") {
    const auto file = ctx.sources().find_or_add("main.c");
    REQUIRE(ctx.sources().set_contents(file, "#pragma once\n"));
    sources.open(file);

    const auto hash = sources.read();
    REQUIRE(hash.starts_directive());
    sources.replay(std::span<const Token>(hash.tok, 1));
    const auto replayed = sources.read();
    CHECK(replayed.tok->is_hash_at_bol());
    CHECK_FALSE(replayed.starts_directive());
  }

  SECTION("lookahead past an ordinary list puts the next token back on the file") {
    const auto file = ctx.sources().find_or_add("main.c");
    REQUIRE(ctx.sources().set_contents(file, "first second\n"));
    sources.open(file);
    auto tokens = lex_text(ctx, "replacement", ctx.short_arena());
    sources.push_tokens(tokens);

    REQUIRE(sources.read().tok->text == "replacement");
    const Token *first = sources.peek();
    REQUIRE(first->text == "first");
    const auto input = sources.read();
    REQUIRE(input.origin == SourceStack::TokenOrigin::File);
    CHECK(input.tok == first);
    sources.put_back(input);
    CHECK(sources.read().tok == first);
    CHECK(sources.read_file_token()->text == "second");
  }

  SECTION("bounded EOF stays pending until its frame finishes") {
    auto outer = lex_text(ctx, "tail", ctx.short_arena());
    sources.push_tokens(outer);
    sources.begin_bounded({});
    const auto eof = sources.read();
    REQUIRE(eof.origin == SourceStack::TokenOrigin::BoundedEof);
    REQUIRE(eof.tok->is_eof());
    sources.put_back(eof);
    CHECK(sources.peek() == eof.tok);
    CHECK(sources.read().tok == eof.tok);
    sources.finish_bounded();
    CHECK(sources.read().tok->text == "tail");
  }

  SECTION("a closed empty invocation returns an empty span") {
    DirectiveProcessor directives(ctx, macros, sources, {});
    auto tokens = lex_text(ctx, "F() tail", ctx.short_arena());
    REQUIRE(tokens.size() == 4);
    sources.begin_bounded(std::span(tokens).subspan(2));

    const auto collected = collect_args(sources, directives, ctx, tokens[0], tokens[1]);
    REQUIRE(collected.argument_tokens.has_value());
    CHECK(collected.argument_tokens->empty());
    CHECK(sources.read().tok->text == "tail");
    REQUIRE(sources.read().origin == SourceStack::TokenOrigin::BoundedEof);
    sources.finish_bounded();
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("an unterminated invocation replays before bounded EOF") {
    DirectiveProcessor directives(ctx, macros, sources, {});
    auto tokens = lex_text(ctx, "F(1", ctx.short_arena());
    REQUIRE(tokens.size() == 3);
    sources.begin_bounded(std::span(tokens).subspan(2));

    const auto collected = collect_args(sources, directives, ctx, tokens[0], tokens[1]);
    CHECK_FALSE(collected.argument_tokens);
    CHECK(collected.pragmas.empty());
    CHECK(sources.read().tok->is_punct(Punct::LParen));
    CHECK(sources.read().tok->text == "1");
    REQUIRE(sources.read().origin == SourceStack::TokenOrigin::BoundedEof);
    sources.finish_bounded();
    REQUIRE(ctx.diagnostics().count() == 1);
    CHECK(ctx.diagnostics().begin()->second.message == to_string(PPUnaryError::UnterminatedInvocation, "F"));
  }

  SECTION("pragma reading stops at the closing parenthesis or first mismatch") {
    const auto [source, consumed, pragma_line] =
        GENERATE(Catch::Generators::table<std::string_view, std::size_t, std::string_view>(
            {{"wrong tail", 1, ""},
             {"(wrong tail", 2, ""},
             {"(\"once\" wrong tail", 3, ""},
             {R"src((L"pack\\value\t") tail)src", 3, R"(#pragma pack\value\t)"},
             {"(\"\") tail", 3, "#pragma "}}));
    CAPTURE(source);
    auto tokens = lex_text(ctx, source, ctx.short_arena());
    REQUIRE(tokens.size() == consumed + 1);
    sources.begin_bounded(tokens);

    const auto operand = read_pragma_operand(sources);
    REQUIRE(operand.tokens.size() == consumed);
    for (std::size_t i = 0; i < consumed; ++i) CHECK(operand.tokens[i].text == tokens[i].text);
    REQUIRE(operand.complete == !pragma_line.empty());
    if (operand.complete) CHECK(destringize(operand.tokens[1]) == pragma_line);
    CHECK(sources.read().tok->text == "tail");
    REQUIRE(sources.read().tok->is_eof());
    sources.finish_bounded();
  }
}
