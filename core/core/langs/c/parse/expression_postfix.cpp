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
std::expected<Expression, ParseError> read_subscript(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const Expression &operand) {
  const Token &open = tokens.advance();
  const auto index = read_comma_expression(tokens, ctx, symbols);
  if (!index) return index;
  else if (const auto close = read_punct(tokens, Punct::RBrack); !close) return std::unexpected(close.error());
  else return subscript(open, operand, *index, ctx);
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
std::expected<Expression, ParseError> read_postfix_suffix(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols, const Expression &operand) {
  if (next_is(tokens, Punct::LBrack)) return read_subscript(tokens, ctx, symbols, operand);
  else if (next_is(tokens, Punct::LParen)) return read_call(tokens, ctx, symbols, operand);
  else if (starts_member_access(tokens)) return read_member_access(tokens, ctx, operand);
  else return read_postfix_increment(tokens, ctx, operand);
}

} // namespace

std::expected<Expression, ParseError> read_postfix_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols) {
  if (starts_parenthesized_type_name(tokens, ctx, symbols)) {
    // A cast is no postfix expression, so a type name here must start a compound literal (C23 6.5.2.5p1).
    const auto type_or_literal = read_type_name_or_compound_literal(tokens, ctx, symbols);
    if (!type_or_literal) return std::unexpected(type_or_literal.error());
    else if (const auto *literal = std::get_if<Expression>(&*type_or_literal)) return *literal;
    else return std::unexpected(missing_syntax(ParseErrorCode::ExpectedExpression, tokens));
  }
  const auto operand = read_primary_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  else return read_postfix_suffixes(tokens, ctx, symbols, *operand);
}

std::expected<Expression, ParseError> read_postfix_suffixes(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols, Expression operand) {
  std::expected<Expression, ParseError> extended = operand;
  while (extended && starts_postfix_suffix(tokens)) extended = read_postfix_suffix(tokens, ctx, symbols, *extended);
  return extended;
}

} // namespace pepp::tc::c
