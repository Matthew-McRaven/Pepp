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
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace {
using pepp::tc::lex::TokenCategory;
using pepp::tc::lex::TokenBuffer;
using pepp::tc::lex::TokenHeader;

struct StubLexer {
  std::vector<u64> values;
  std::size_t index = 0;
  pepp::bts::ObjectArena arena;
  TokenHeader *last_token = nullptr;

  explicit StubLexer(std::vector<u64> ints) : values(std::move(ints)) {}

  TokenHeader *next_token() {
    auto *tok = arena.make<TokenHeader>();
    last_token = tok;
    if (index >= values.size()) {
      tok->category = TokenCategory::Eof;
      return tok;
    }
    tok->category = TokenCategory::Int;
    tok->value = values[index++];
    return tok;
  }
  pepp::bts::ObjectArena &token_arena() noexcept { return arena; }
  void release_tokens() { arena.reset(); }
};
} // namespace

TEST_CASE("TokenBuffer rejects invalid operations", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using Buffer = TokenBuffer<TokenHeader, StubLexer>;
  StubLexer lexer({10, 20});
  Buffer buffer(lexer);

  SECTION("rejects lookahead offsets before adding them to the cursor") {
    const auto &first = buffer.advance();
    buffer.peek();
    auto *replacement = buffer.make_token(TokenHeader{});
    CHECK_THROWS_AS(buffer.replace(std::numeric_limits<std::size_t>::max(), replacement), std::out_of_range);
    CHECK(buffer.matched().front() == &first);
    CHECK(buffer.advance().value == 20);
  }

  SECTION("rejects rollback after an ancestor discards the saved rewrites") {
    const auto *original = &buffer.peek();
    Buffer::Savepoint outer(buffer);
    TokenHeader *const halves[] = {buffer.make_token(*original), buffer.make_token(*original)};
    buffer.split(0, halves);
    CHECK(&buffer.advance() == halves[0]);
    CHECK(&buffer.advance() == halves[1]);
    Buffer::Savepoint inner(buffer);

    outer.rollback();
    REQUIRE_THROWS_AS(inner.rollback(), std::logic_error);
    CHECK(buffer.matched().empty());
    CHECK(&buffer.peek() == original);

    TokenHeader *const reversed[] = {halves[1], halves[0]};
    buffer.split(0, reversed);
    REQUIRE_THROWS_AS(inner.rollback(), std::logic_error);
    CHECK(buffer.matched().empty());
    CHECK(&buffer.peek() == halves[1]);
  }

  SECTION("rejects early checkpoint destruction") {
    Buffer::Checkpoint oldest(buffer);
    auto middle = std::make_unique<Buffer::Checkpoint>(buffer);
    Buffer::Savepoint youngest(buffer);
    CHECK_THROWS_AS(buffer.release(), std::logic_error);
    CHECK_THROWS_AS(delete middle.release(), std::logic_error);
  }

  SECTION("preserves the original exception during early checkpoint destruction") {
    std::unique_ptr<Buffer::Savepoint> inner;
    const auto unwind = [&] {
      Buffer::Checkpoint outer(buffer);
      inner = std::make_unique<Buffer::Savepoint>(buffer);
      throw std::runtime_error("Original error");
    };
    CHECK_THROWS_AS(unwind(), std::runtime_error);
    REQUIRE(inner);
    CHECK_NOTHROW(delete inner.release());
  }
}

TEST_CASE("TokenBuffer savepoints and release", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  StubLexer lexer({10, 20, 30, 40});
  TokenBuffer<TokenHeader, StubLexer> buffer(lexer);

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
    const auto *peeked = &buffer.peek();
    CHECK(peeked == lexer.last_token);
    CHECK(&buffer.advance() == peeked);
  }

  SECTION("rolls back inside nested savepoints") {
    {
      TokenBuffer<TokenHeader, StubLexer>::Savepoint outer(buffer);
      const auto outer_start = outer.token_index();
      CHECK(buffer.advance().value == 10);
      {
        TokenBuffer<TokenHeader, StubLexer>::Savepoint inner(buffer);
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
      TokenBuffer<TokenHeader, StubLexer>::Checkpoint outer(buffer);
      {
        TokenBuffer<TokenHeader, StubLexer>::Checkpoint inner(buffer);
        CHECK(buffer.advance().value == 10);
      }
      CHECK(buffer.matched().size() == 1);
    }
    CHECK(buffer.buffered_count() == 0);
  }

  SECTION("rolls back an outer checkpoint while an inner checkpoint is alive when tokens were only read") {
    TokenBuffer<TokenHeader, StubLexer>::Checkpoint outer(buffer);
    CHECK(buffer.advance().value == 10);
    {
      TokenBuffer<TokenHeader, StubLexer>::Checkpoint inner(buffer);
      CHECK(buffer.advance().value == 20);
      outer.rollback();
    }
    CHECK(buffer.matched().empty());
    CHECK(buffer.peek().value == 10);
  }

  SECTION("replays a pushed token after a rollback") {
    TokenBuffer<TokenHeader, StubLexer>::Savepoint cp(buffer);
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
  TokenBuffer<TokenHeader, StubLexer> buffer(lexer);
  const auto *original = &buffer.peek();
  const auto token = [&](u64 value) {
    TokenHeader tok;
    tok.category = TokenCategory::Int;
    tok.value = value;
    return buffer.make_token(tok);
  };

  SECTION("replace and split show through advance()") {
    TokenBuffer<TokenHeader, StubLexer>::Savepoint cp(buffer);
    buffer.replace(0, token(11));
    CHECK(buffer.advance().value == 11);
    CHECK(buffer.peek().value == 20);
    TokenHeader *const halves[] = {token(21), token(22)};
    buffer.split(0, halves);
    CHECK(buffer.advance().value == 21);
    CHECK(buffer.advance().value == 22);
    CHECK(buffer.advance().value == 30);
  }

  SECTION("release keeps a rewritten token until the buffer empties and reads again") {
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.peek().value == 20);
    buffer.replace(0, token(21));
    buffer.release();
    const auto &replaced = buffer.advance();
    buffer.release();
    CHECK(replaced.value == 21);
    CHECK(buffer.peek().value == 30);
  }

  SECTION("rollback restores the original tokens, innermost first") {
    TokenBuffer<TokenHeader, StubLexer>::Savepoint outer(buffer);
    buffer.replace(0, token(11));
    {
      TokenBuffer<TokenHeader, StubLexer>::Savepoint inner(buffer);
      TokenHeader *const halves[] = {token(12), token(13)};
      buffer.split(0, halves);
      CHECK(buffer.lookahead().size() == 2);
      inner.rollback();
    }
    CHECK(buffer.peek().value == 11);
    CHECK(buffer.lookahead().size() == 1);
    outer.rollback();
    CHECK(&buffer.advance() == original);
    CHECK(buffer.advance().value == 20);
  }

  SECTION("an outer rollback undoes rewrites that a moved, committed savepoint kept") {
    TokenBuffer<TokenHeader, StubLexer>::Savepoint outer(buffer);
    TokenBuffer<TokenHeader, StubLexer>::Savepoint inner(buffer);
    buffer.replace(0, token(11));
    inner.commit();
    auto moved = std::move(inner);
    moved.rollback();
    CHECK(buffer.peek().value == 11);
    outer.rollback();
    CHECK(&buffer.peek() == original);
  }
}
