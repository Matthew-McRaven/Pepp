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
#include "core/langs/c/parse/declaration_static_assert.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/adjacent_string_literals.hpp"
#include "core/langs/c/parse/expression.hpp"

namespace pepp::tc::c {

namespace {

// Consume an optional ',' and the adjacent string literals after it, and return the literals. Return no literals if
// there is no ','. Reject a ',' with no string literal after it.
std::span<Token *const> parse_message(Cursor &tokens, CompileContext &ctx) {
  if (!match(tokens, Punct::Comma)) return std::span<Token *const>{};
  else if (!next_is_string(tokens)) throw missing_syntax_at_next(ParseErrorCode::ExpectedStringLiteral, tokens);
  const auto literals = parse_string_literals(tokens, ctx);
  // Called only to reject mixed prefixes and text that the joined prefix cannot encode.
  join_string_literals(literals, ctx);
  return literals;
}

} // namespace

void parse_static_assert_declaration(ParserState &parser) {
  const Token keyword = parser.tokens.advance();
  expect_punct(parser.tokens, Punct::LParen);
  const BracketScope bracket(parser);
  const auto condition = parse_conditional_expression(parser);
  const auto message = parse_message(parser.tokens, parser.ctx);
  // C23 makes the message of a static assertion optional (C23 6.7.11p1).
  if (message.empty() && parser.ctx.options().std < LangStandard::C23)
    throw ParseError{ParseErrorCode::StaticAssertWithoutMessageRequiresC23, keyword};
  expect_punct(parser.tokens, Punct::RParen);
  const auto value = evaluate_integer_constant(condition);
  if (!value) throw to_parse_error(value.error());
  // C23 6.7.11p3 rejects a zero condition.
  else if (value->bits == 0)
    throw ParseError{ParseErrorCode::StaticAssertFailed, condition.site,
                     message.empty() ? std::string_view{} : joined_source_text(message, parser.ctx)};
  expect_punct(parser.tokens, Punct::Semi);
}

} // namespace pepp::tc::c
