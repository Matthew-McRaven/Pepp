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

#include "core/compile/lex/token_cursor.hpp"
#include <catch/catch.hpp>
#include <vector>

namespace {
using pepp::tc::lex::TokenCategory;
using pepp::tc::lex::TokenCursor;
using pepp::tc::lex::TokenHeader;

struct StubLexer {
  std::vector<u64> values;
  std::size_t index = 0;

  TokenHeader next_token() {
    TokenHeader tok;
    if (index >= values.size()) {
      tok.category = TokenCategory::Eof;
      return tok;
    }
    tok.category = TokenCategory::Int;
    tok.value = values[index++];
    return tok;
  }
};

// A lexer that returns pointers to tokens it owns.
struct PointerLexer {
  std::vector<TokenHeader> storage;
  std::size_t index = 0;

  TokenHeader *next_token() { return &storage[index++]; }
};
} // namespace

TEST_CASE("TokenCursor checkpoint and reclamation", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  StubLexer lexer{{10, 20, 30, 40}};
  TokenCursor<StubLexer, TokenHeader> cursor(lexer);

  SECTION("reclaims tokens when no checkpoint is active") {
    CHECK(cursor.advance().value == 10);
    CHECK(cursor.buffered_count() == 0);
    CHECK(cursor.advance().value == 20);
    CHECK(cursor.buffered_count() == 0);
  }

  SECTION("a lexer returning pointers keeps its tokens in place") {
    PointerLexer pointers{std::vector<TokenHeader>(2)};
    TokenCursor<PointerLexer, TokenHeader> pointer_cursor(pointers);
    CHECK(&pointer_cursor.peek() == &pointers.storage[0]);
    CHECK(&pointer_cursor.advance() == &pointers.storage[0]);
  }

  SECTION("rolls back inside a checkpoint and reclaims when the last checkpoint exits") {
    {
      TokenCursor<StubLexer, TokenHeader>::Checkpoint outer(cursor);
      const auto outer_start = outer.token_index();
      CHECK(cursor.advance().value == 10);
      {
        TokenCursor<StubLexer, TokenHeader>::Checkpoint inner(cursor);
        CHECK(cursor.advance().value == 20);
        CHECK(cursor.advance().value == 30);
        inner.rollback();
      }
      CHECK(cursor.peek().value == 20);
      CHECK(cursor.matched_after(outer_start).size() == 1);
      CHECK(cursor.advance().value == 20);
      CHECK(cursor.advance().value == 30);
      CHECK(cursor.buffered_count() == 3);
    }
    CHECK(cursor.buffered_count() == 0);
    CHECK(cursor.peek().value == 40);
  }

  SECTION("replays a pushed token after a rollback") {
    TokenCursor<StubLexer, TokenHeader>::Checkpoint cp(cursor);
    CHECK(cursor.advance().value == 10);
    CHECK(cursor.lookahead().empty());
    TokenHeader pushed;
    pushed.category = TokenCategory::Ident;
    cursor.push(pushed);
    CHECK(cursor.lookahead().size() == 1);
    CHECK(cursor.advance().category == TokenCategory::Ident);
    CHECK(cursor.matched().size() == 2);
    cp.rollback();
    CHECK(cursor.matched().empty());
    CHECK(cursor.advance().value == 10);
    CHECK(cursor.advance().category == TokenCategory::Ident);
    CHECK(cursor.advance().value == 20);
  }
}
