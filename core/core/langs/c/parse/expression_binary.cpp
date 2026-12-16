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
#include "core/langs/c/parse/expression_binary.hpp"
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/constant_expression.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_cast.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Convert a null pointer constant to the pointer type of the other side of '==' or '!=' (C23 6.5.9p2, p6). Any other
// operand passes through decayed.
Expression convert_null_pointer(expr::BinaryOp op, const Expression &operand, const Expression &decayed,
                                TypeRef other, CompileContext &ctx) {
  const bool is_equality = op == expr::BinaryOp::Equal || op == expr::BinaryOp::NotEqual;
  if (is_equality && is_pointer(other) && is_null_pointer_constant(operand))
    return convert_implicitly(decayed, other, ctx);
  else return decayed;
}

} // namespace

std::expected<Expression, ParseError> apply_binary_operator(expr::BinaryOp op, const Token &token,
                                                            const Expression &lhs, const Expression &rhs,
                                                            CompileContext &ctx) {
  const auto decayed_lhs = decay(lhs, ctx);
  const auto decayed_rhs = decay(rhs, ctx);
  const auto lhs_operand = convert_null_pointer(op, lhs, decayed_lhs, decayed_rhs.type.type, ctx);
  const auto rhs_operand = convert_null_pointer(op, rhs, decayed_rhs, decayed_lhs.type.type, ctx);
  const auto types =
      binary_operand_types(op, lhs_operand.type.type, rhs_operand.type.type, ctx.types(), ctx.builtin_types());
  if (!types)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::InvalidOperands, .site = token, .quoted_text = expr::to_string(op)});
  auto &arena = ctx.long_arena();
  const BinaryExpression node{op, arena.make<Expression>(convert_implicitly(lhs_operand, types->lhs, ctx)),
                              arena.make<Expression>(convert_implicitly(rhs_operand, types->rhs, ctx))};
  return Expression{{types->result, {}}, ValueCategory::RValue, token, node};
}

namespace {

// Read a cast expression and the operators after it whose precedence is at least the given minimum.
std::expected<Expression, ParseError> read_operators(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, int min_precedence) {
  const auto first = read_cast_expression(tokens, ctx, symbols);
  if (!first) return first;
  Expression lhs = *first;
  for (auto op = binary_op_of(tokens.peek()); op && expr::precedence(*op) >= min_precedence;
       op = binary_op_of(tokens.peek())) {
    const Token &token = tokens.advance();
    // Read the right operand one precedence level higher, so that operators of equal precedence group to the left.
    const auto rhs = read_operators(tokens, ctx, symbols, expr::precedence(*op) + 1);
    if (!rhs) return rhs;
    const auto applied = apply_binary_operator(*op, token, lhs, *rhs, ctx);
    if (!applied) return applied;
    lhs = *applied;
  }
  return lhs;
}

} // namespace

std::expected<Expression, ParseError> read_binary_expression(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  return read_operators(tokens, ctx, symbols, 0);
}

} // namespace pepp::tc::c
