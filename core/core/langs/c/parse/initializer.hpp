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
#pragma once
#include <expected>
#include <variant>
#include <vector>
#include "core/integers.h"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"

namespace pepp::tc::c {

// The subscript of a '[' designator.
struct ArraySubscript {
  u64 value;
  SourceSite site;
};

// A '[' or '.' designator (C23 6.7.10p1).
struct Designator {
  // The site of the '[' or '.'.
  SourceSite site;
  // A nonnegative subscript, or the name of a member.
  std::variant<ArraySubscript, Token> target;
};

// An initializer read without the type of its object.
struct ParsedInitializer {
  // Empty unless a designation precedes the initializer.
  std::vector<Designator> designators;
  // The first token of the expression or of the '{', after any designation.
  Token start;
  // The expression, or the items of a braced list (none for '{}'). An #embed run is an Expression
  // holding an EmbedExpression.
  std::variant<Expression, std::vector<ParsedInitializer>> value;
};

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// Returns the initializer unconverted, since no type is needed. Rejects '{}' before C23.
std::expected<ParsedInitializer, ParseError> parse_initializer(ParserState &parser);

// Reads an initializer like parse_initializer, but returns an error at the caller's site if it declares a tag, which an
// underspecified declaration forbids (C23 6.7p5).
std::expected<ParsedInitializer, ParseError> parse_initializer_without_tags(ParserState &parser, SourceSite site);

} // namespace pepp::tc::c
