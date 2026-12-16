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
#include "core/langs/c/parse/expression_size_query.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the unary operation on the converted operand, or InvalidOperand at the operator token if the operand's type
// is rejected.
std::expected<Expression, ParseError> apply_operator(expr::UnaryOp op, const Token &token, const Expression &operand,
                                                     CompileContext &ctx) {
  const auto value = decay(operand, ctx);
  const auto types = unary_operand_types(op, value.type.type, ctx.builtin_types());
  if (!types)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::InvalidOperand, .site = token, .quoted_text = expr::to_string(op)});
  const UnaryExpression node{op, ctx.long_arena().make<Expression>(convert_implicitly(value, types->operand, ctx))};
  return Expression{{types->result, {}}, ValueCategory::RValue, token, node};
}

} // namespace

std::expected<Expression, ParseError> read_unary_expression(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols) {
  if (is_size_query(tokens.peek(), ctx)) return read_size_query_expression(tokens, ctx, symbols);
  else if (next_is(tokens, Punct::Amp) || next_is(tokens, Punct::Star))
    return read_address_expression(tokens, ctx, symbols);
  else if (is_increment_op(tokens.peek())) return read_prefix_increment(tokens, ctx, symbols);
  const auto op = unary_op_of(tokens.peek());
  if (!op) return read_postfix_expression(tokens, ctx, symbols);
  const Token &token = tokens.advance();
  const auto operand = read_cast_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  else return apply_operator(*op, token, *operand, ctx);
}

} // namespace pepp::tc::c
