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

#include "core/langs/c/pp/embed_parameters.hpp"
#include <algorithm>
#include <string_view>
#include <vector>
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

constexpr std::string_view limit_parameter = "limit";

// Returns a standard parameter's name without its optional leading and trailing "__" (C23 6.10p5).
std::string_view strip_underscores(std::string_view name) {
  if (name.size() > 4 && name.starts_with("__") && name.ends_with("__")) name = name.substr(2, name.size() - 4);
  return name;
}

// Returns the closing bracket for an opening bracket token, or nothing for any other token.
std::optional<Punct> closing_bracket(const Token &tok) {
  if (tok.is_punct(Punct::LParen)) return Punct::RParen;
  else if (tok.is_punct(Punct::LBrack)) return Punct::RBrack;
  else if (tok.is_punct(Punct::LCurly)) return Punct::RCurly;
  else return std::nullopt;
}

// <pp-parameter-clause> ::= '(' <pp-balanced-token-sequence>? ')'  (C23 6.10p1)
// Returns the clause with its parentheses, or nothing if the '(' has no match. The next token must be the '('.
std::optional<std::span<Token>> read_balanced_clause(SpanCursor &cursor) {
  const auto clause = cursor.rest();
  std::vector<Punct> closers;
  std::size_t length = 0;
  do {
    if (const auto closer = closing_bracket(clause[length])) closers.push_back(*closer);
    else if (clause[length].is_punct(closers.back())) closers.pop_back();
    ++length;
  } while (!closers.empty() && length < clause.size());
  if (!closers.empty()) return std::nullopt;
  cursor.skip(length);
  return clause.first(length);
}

} // namespace

std::expected<EmbedParameters, PPError> read_embed_parameters(SpanCursor &cursor) {
  EmbedParameters parameters;
  while (!cursor.at_end()) {
    const Token &name = cursor.advance();
    const bool is_identifier = name.category == TokenCategory::Ident;
    if (is_identifier && match(cursor, Punct::Colon2)) {
      const auto spelling = fmt::format("{}::{}", name.text, cursor.advance().text);
      return std::unexpected(PPError(name, PPUnaryError::UnknownEmbedParameter, spelling));
    } else if (!is_identifier || strip_underscores(name.text) != limit_parameter)
      return std::unexpected(PPError(name, PPUnaryError::UnknownEmbedParameter, name.text));
    else if (parameters.limit)
      return std::unexpected(PPError(name, PPUnaryError::DuplicateEmbedParameter, limit_parameter));
    else if (!cursor.peek().is_punct(Punct::LParen))
      return std::unexpected(PPError(name, PPUnaryError::ExpectedLParenAfter, limit_parameter));
    const Token &open_paren = cursor.peek();
    const auto clause = read_balanced_clause(cursor);
    if (!clause) return std::unexpected(PPError(open_paren, PPUnaryError::ExpectedRParenAfterOperand, limit_parameter));
    const auto defined = std::ranges::find_if(*clause, [](const Token &tok) { return tok.is_ident(PPIdent::Defined); });
    if (defined != clause->end()) return std::unexpected(PPError(*defined, PPNullaryError::DefinedInEmbedParameter));
    parameters.limit = *clause;
  }
  return parameters;
}

} // namespace pepp::tc::c
