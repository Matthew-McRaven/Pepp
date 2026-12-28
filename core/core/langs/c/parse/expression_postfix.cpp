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
#include "core/langs/c/parse/expression_postfix.hpp"
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/expression_address.hpp"
#include "core/langs/c/parse/expression_binary.hpp"
#include "core/langs/c/parse/expression_call.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/expression_compound_literal.hpp"
#include "core/langs/c/parse/expression_increment.hpp"
#include "core/langs/c/parse/expression_member.hpp"
#include "core/langs/c/parse/expression_primary.hpp"
#include "core/langs/c/parse/type_name.hpp"

namespace pepp::tc::c {

namespace {

// Returns the indirection of the sum of the two operands (C23 6.5.2.1p2).
std::expected<Expression, ParseError> subscript(const Token &open, const Expression &operand, const Expression &index,
                                                CompileContext &ctx) {
  const auto sum = apply_binary_operator(expr::BinaryOp::Add, open, operand, index, ctx);
  // The sum is a pointer only if, after array decay, one operand points to a complete object type and the other is an
  // integer (C23 6.5.2.1p1).
  if (!sum || !is_pointer(sum->type.type))
    return std::unexpected(ParseError{.code = ParseErrorCode::InvalidSubscript, .site = open});
  else return apply_indirection(open, *sum, ctx);
}

// Read '[' <expression> ']' and return the operand subscripted by the expression.
std::expected<Expression, ParseError> parse_subscript(ParserState &parser, const Expression &operand) {
  const Token &open = parser.tokens.advance();
  const auto index = parse_expression(parser);
  if (!index) return index;
  else if (const auto close = read_punct(parser.tokens, Punct::RBrack); !close) return std::unexpected(close.error());
  else return subscript(open, operand, *index, parser.ctx);
}

// Returns true if the next token is a '.' or '->'.
bool starts_member_access(ParserTokens &tokens) {
  return next_is(tokens, Punct::Dot) || next_is(tokens, Punct::Arrow);
}

// Returns true if the next token is a '[', '(', '.', '->', '++' or '--' (C23 6.5.2).
bool starts_postfix_suffix(ParserTokens &tokens) {
  return next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::LParen) || starts_member_access(tokens) ||
         is_increment_op(tokens.peek());
}

// Read the subscript, call, member access or increment at the next token, which must satisfy starts_postfix_suffix, and
// return the extended operand.
std::expected<Expression, ParseError> parse_postfix_suffix(ParserState &parser, const Expression &operand) {
  if (next_is(parser.tokens, Punct::LBrack)) return parse_subscript(parser, operand);
  else if (next_is(parser.tokens, Punct::LParen)) return parse_call(parser, operand);
  else if (starts_member_access(parser.tokens)) return parse_member_access(parser.tokens, parser.ctx, operand);
  else return parse_postfix_increment(parser.tokens, parser.ctx, operand);
}

} // namespace

std::expected<Expression, ParseError> parse_postfix_expression(ParserState &parser) {
  if (starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) {
    // A cast is no postfix expression, so a type name here must start a compound literal (C23 6.5.2.5p1).
    const auto type_or_literal = parse_type_name_or_compound_literal(parser);
    if (!type_or_literal) return std::unexpected(type_or_literal.error());
    else if (const auto *literal = std::get_if<Expression>(&*type_or_literal)) return *literal;
    else return std::unexpected(missing_syntax(ParseErrorCode::ExpectedExpression, parser.tokens));
  }
  const auto operand = parse_primary_expression(parser);
  if (!operand) return operand;
  else return parse_postfix_suffixes(parser, *operand);
}

std::expected<Expression, ParseError> parse_postfix_suffixes(ParserState &parser, Expression operand) {
  std::expected<Expression, ParseError> extended = operand;
  while (extended && starts_postfix_suffix(parser.tokens)) extended = parse_postfix_suffix(parser, *extended);
  return extended;
}

} // namespace pepp::tc::c
