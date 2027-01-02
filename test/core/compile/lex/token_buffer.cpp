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
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/lex/punct.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace {
using pepp::tc::lex::Punct;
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
    tok->category = TokenCategory::IntegerConstant;
    tok->value = values[index++];
    return tok;
  }
  void release_tokens() { arena.reset(); }
};
} // namespace

TEST_CASE("TokenBuffer release and marks", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  StubLexer lexer({10, 20, 30, 40});
  TokenBuffer<TokenHeader, StubLexer> buffer(lexer);

  SECTION("release() drops consumed tokens, which stay valid until the next peek()") {
    CHECK(buffer.advance().value == 10);
    const auto &last = buffer.advance();
    CHECK(last.value == 20);
    CHECK(buffer.matched().size() == 2);
    buffer.release();
    CHECK(buffer.matched().empty());
    CHECK(buffer.lookahead().empty());
    CHECK(last.value == 20);
  }

  SECTION("release() keeps tokens peeked but not consumed") {
    CHECK(buffer.advance().value == 10);
    CHECK(buffer.peek().value == 20);
    buffer.release();
    CHECK(buffer.matched().empty());
    CHECK(buffer.lookahead().size() == 1);
    CHECK(buffer.advance().value == 20);
  }

  SECTION("buffers the pointer the source returns") {
    const auto *peeked = &buffer.peek();
    CHECK(peeked == lexer.last_token);
    CHECK(match_punct(buffer, Punct::Comma) == nullptr);
    CHECK(match(buffer, TokenCategory::IntegerConstant) == peeked);
    TokenHeader comma;
    comma.category = TokenCategory::Punctuator;
    comma.set_subcategory(Punct::Comma);
    buffer.push(&comma);
    CHECK(match(buffer, TokenCategory::IntegerConstant) == nullptr);
    CHECK(match_punct(buffer, Punct::Comma) == &comma);
  }

  SECTION("peek() buffers up to an offset without consuming") {
    CHECK(buffer.advance().value == 10);
    buffer.release();
    CHECK(buffer.peek(1).value == 30);
    CHECK(buffer.peek().value == 20);
    CHECK(buffer.lookahead().size() == 2);
    CHECK(buffer.matched().empty());
    CHECK(buffer.advance().value == 20);
    CHECK(buffer.peek(1).value == 40);
  }

  SECTION("release() throws until the outermost mark ends, which releases the tokens") {
    {
      TokenBuffer<TokenHeader, StubLexer>::Mark outer(buffer);
      CHECK(buffer.advance().value == 10);
      {
        TokenBuffer<TokenHeader, StubLexer>::Mark inner(buffer);
        CHECK(buffer.advance().value == 20);
        const auto inner_tokens = buffer.matched_after(inner.token_index());
        REQUIRE(inner_tokens.size() == 1);
        CHECK(inner_tokens.front()->value == 20);
        CHECK_THROWS_AS(buffer.release(), std::logic_error);
      }
      CHECK(buffer.matched().size() == 2);
    }
    CHECK(buffer.matched().empty());
  }
}
