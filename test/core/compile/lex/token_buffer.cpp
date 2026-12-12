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
#include <cstddef>
#include <deque>
#include <utility>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"

namespace {
using pepp::tc::lex::TokenCategory;
using pepp::tc::lex::TokenBuffer;
using pepp::tc::lex::TokenHeader;

// A source of the given integers, followed by Eof. Tokens stay in place for the life of the source.
struct StubLexer {
  std::vector<u64> values;
  std::size_t index = 0;
  std::deque<TokenHeader> storage;

  explicit StubLexer(std::vector<u64> ints) : values(std::move(ints)) {}

  TokenHeader *next_token() {
    TokenHeader &tok = storage.emplace_back();
    if (index >= values.size()) {
      tok.category = TokenCategory::Eof;
      return &tok;
    }
    tok.category = TokenCategory::Int;
    tok.value = values[index++];
    return &tok;
  }
  void release_tokens() {}
};
} // namespace

TEST_CASE("TokenBuffer savepoints and release", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  StubLexer lexer({10, 20, 30, 40});
  TokenBuffer<StubLexer, TokenHeader> buffer(lexer);

  SECTION("keeps consumed tokens until release() drops them") {
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.advance().value == 20);
    CHECK(buffer.matched().size() == 2);
    buffer.release();
    CHECK(buffer.buffered_count() == 0);
    CHECK(buffer.matched().empty());
  }

  SECTION("release() keeps tokens peeked but not consumed") {
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.peek().value == 20);
    buffer.release();
    CHECK(buffer.buffered_count() == 1);
    CHECK(buffer.advance().value == 20);
  }

  SECTION("buffers the pointer the source returns") {
    const auto *token = &buffer.peek();
    REQUIRE_FALSE(lexer.storage.empty());
    CHECK(token == &lexer.storage.front());
    CHECK(&buffer.advance() == token);
  }

  SECTION("rolls back inside nested savepoints") {
    {
      TokenBuffer<StubLexer, TokenHeader>::Savepoint outer(buffer);
      const auto outer_start = outer.token_index();
      CHECK(buffer.advance().value == 10);
      {
        TokenBuffer<StubLexer, TokenHeader>::Savepoint inner(buffer);
        CHECK(buffer.advance().value == 20);
        CHECK(buffer.advance().value == 30);
        inner.rollback();
      }
      CHECK(buffer.peek().value == 20);
      CHECK(buffer.matched_after(outer_start).size() == 1);
      CHECK(buffer.advance().value == 20);
      CHECK(buffer.advance().value == 30);
      CHECK(buffer.buffered_count() == 3);
    }
    buffer.release();
    CHECK(buffer.buffered_count() == 0);
    CHECK(buffer.peek().value == 40);
  }

  SECTION("a checkpoint releases the consumed tokens when the outermost one ends") {
    {
      TokenBuffer<StubLexer, TokenHeader>::Checkpoint outer(buffer);
      {
        TokenBuffer<StubLexer, TokenHeader>::Checkpoint inner(buffer);
        CHECK(buffer.advance().value == 10);
      }
      CHECK(buffer.matched().size() == 1);
    }
    CHECK(buffer.buffered_count() == 0);
  }

  SECTION("replays a pushed token after a rollback") {
    TokenBuffer<StubLexer, TokenHeader>::Savepoint cp(buffer);
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.lookahead().empty());
    TokenHeader pushed;
    pushed.category = TokenCategory::Ident;
    buffer.push(&pushed);
    CHECK(buffer.lookahead().size() == 1);
    CHECK(buffer.advance().category == TokenCategory::Ident);
    CHECK(buffer.matched().size() == 2);
    cp.rollback();
    CHECK(buffer.matched().empty());
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.advance().category == TokenCategory::Ident);
    CHECK(buffer.advance().value == 20);
  }
}

TEST_CASE("TokenBuffer rewrites lookahead and rollback undoes it",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  StubLexer lexer({10, 20, 30});
  TokenBuffer<StubLexer, TokenHeader> buffer(lexer);
  buffer.peek();
  const auto token = [&](u64 value) {
    TokenHeader tok;
    tok.category = TokenCategory::Int;
    tok.value = value;
    return buffer.make_token(tok);
  };

  SECTION("replace and split show through advance()") {
    TokenBuffer<StubLexer, TokenHeader>::Savepoint cp(buffer);
    buffer.replace(0, token(11));
    CHECK(buffer.advance().value == 11);
    CHECK(buffer.peek().value == 20);
    TokenHeader *const halves[] = {token(21), token(22)};
    buffer.split(0, halves);
    CHECK(buffer.advance().value == 21);
    CHECK(buffer.advance().value == 22);
    CHECK(buffer.advance().value == 30);
  }

  SECTION("rollback restores the original tokens, innermost first") {
    TokenBuffer<StubLexer, TokenHeader>::Savepoint outer(buffer);
    buffer.replace(0, token(11));
    {
      TokenBuffer<StubLexer, TokenHeader>::Savepoint inner(buffer);
      TokenHeader *const halves[] = {token(12), token(13)};
      buffer.split(0, halves);
      CHECK(buffer.lookahead().size() == 2);
      inner.rollback();
    }
    CHECK(buffer.peek().value == 11);
    CHECK(buffer.lookahead().size() == 1);
    outer.rollback();
    CHECK(&buffer.advance() == &lexer.storage[0]);
    CHECK(buffer.advance().value == 20);
  }

  SECTION("an outer rollback undoes rewrites that a moved, committed savepoint kept") {
    TokenBuffer<StubLexer, TokenHeader>::Savepoint outer(buffer);
    TokenBuffer<StubLexer, TokenHeader>::Savepoint inner(buffer);
    buffer.replace(0, token(11));
    inner.commit();
    auto moved = std::move(inner);
    moved.rollback();
    CHECK(buffer.peek().value == 11);
    outer.rollback();
    CHECK(&buffer.peek() == &lexer.storage[0]);
  }
}
