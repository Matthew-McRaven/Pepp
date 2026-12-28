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
#include "core/langs/c/parse/expression_unary.hpp"
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_address.hpp"
#include "core/langs/c/parse/expression_cast.hpp"
#include "core/langs/c/parse/expression_increment.hpp"
#include "core/langs/c/parse/expression_postfix.hpp"
#include "core/langs/c/parse/expression_sizeof_alignof.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the unary operation on the converted operand.
std::expected<Expression, ParseError> apply_operator(expr::UnaryOp op, const Token &token, const Expression &operand,
                                                     CompileContext &ctx) {
  const auto value = decay(operand, ctx);
  const auto types = unary_operand_types(op, bit_field_promoted_type(value, ctx), ctx.builtin_types());
  // '+' and '-' take an arithmetic operand, '~' an integer, and '!' a scalar (C23 6.5.3.3p1).
  if (!types) return std::unexpected(error_at(ParseErrorCode::InvalidOperand, token));
  const UnaryExpression node{op, ctx.long_arena().make<Expression>(convert_implicitly(value, types->operand, ctx))};
  return Expression{{types->result, {}}, ValueCategory::RValue, token, node};
}

} // namespace

std::expected<Expression, ParseError> parse_unary_expression(ParserState &parser) {
  if (is_sizeof_alignof(parser.tokens.peek(), parser.ctx)) return parse_sizeof_alignof_expression(parser);
  else if (next_is(parser.tokens, Punct::Amp) || next_is(parser.tokens, Punct::Star))
    return parse_address_expression(parser);
  else if (is_increment_op(parser.tokens.peek())) return parse_prefix_increment(parser);
  const auto op = unary_op_of(parser.tokens.peek());
  if (!op) return parse_postfix_expression(parser);
  const Token &token = parser.tokens.advance();
  const auto operand = parse_cast_expression(parser);
  if (!operand) return operand;
  else return apply_operator(*op, token, *operand, parser.ctx);
}

} // namespace pepp::tc::c
