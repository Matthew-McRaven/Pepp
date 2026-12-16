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
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/string_run.hpp"

namespace pepp::tc::c {

namespace {

// Consume an optional ',' and the adjacent string literals after it, and return the literals. Return no literals if
// there is no ','. Reject a ',' with no string literal after it, and literals that cannot be joined.
std::expected<std::span<Token *const>, ParseError> read_message(ParserTokens &tokens, CompileContext &ctx) {
  if (!match(tokens, Punct::Comma)) return std::span<Token *const>{};
  if (!next_is_string(tokens)) {
    const auto &token = tokens.peek();
    if (token.is_eof()) return std::unexpected(missing_syntax(ParseErrorCode::ExpectedStringLiteral, tokens));
    else
      return std::unexpected(
          ParseError{.code = ParseErrorCode::ExpectedStringLiteral, .site = token, .prefer_token_diagnostic = true});
  }
  const auto literals = read_string_literals(tokens, ctx);
  if (const auto checked = check_string_literals(literals, ctx); !checked) return std::unexpected(checked.error());
  else return literals;
}

} // namespace

std::expected<void, ParseError> read_declaration_static_assert(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols) {
  const Token keyword = tokens.advance();
  if (const auto open = read_punct(tokens, Punct::LParen, ParseErrorCode::ExpectedLeftParen); !open) return open;
  const auto condition = read_conditional_expression(tokens, ctx, symbols);
  if (!condition) return std::unexpected(condition.error());
  const auto message = read_message(tokens, ctx);
  if (!message) return std::unexpected(message.error());
  // C23 makes the message of a static assertion optional (C23 6.7.11p1).
  else if (message->empty() && ctx.options().std < CStd::C23)
    return std::unexpected(ParseError{ParseErrorCode::StaticAssertMessageRequiresC23, keyword});
  if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed) return closed;
  const auto value = evaluate_integer_constant(*condition);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  // C23 6.7.11p3 rejects a zero condition.
  else if (value->bits == 0)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::StaticAssertFailed,
                   .site = condition->site,
                   .quoted_text = message->empty() ? std::string_view{} : joined_source_text(*message, ctx)});
  else return read_punct(tokens, Punct::Semi, ParseErrorCode::ExpectedSemicolon);
}

} // namespace pepp::tc::c
