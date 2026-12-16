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
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

namespace {

bool is_equality_operator(expr::BinaryOp op) noexcept {
  return op == expr::BinaryOp::Equal || op == expr::BinaryOp::NotEqual;
}

// Returns the operand types chosen for the operator, or nullopt if it rejects the operands. '==' and '!=' keep both
// types of a nullptr_t operand and a null pointer constant (C23 6.5.9p2), which only the constant's value identifies.
std::optional<BinaryOperandTypes> chosen_operand_types(expr::BinaryOp op, const Expression &lhs, const Expression &rhs,
                                                       CompileContext &ctx) {
  const TypeRef lhs_type = lhs.type.type;
  const TypeRef rhs_type = rhs.type.type;
  if (is_equality_operator(op) && ((is_nullptr_t(lhs_type) && is_null_pointer_constant(rhs)) ||
                                   (is_nullptr_t(rhs_type) && is_null_pointer_constant(lhs))))
    return BinaryOperandTypes{lhs_type, rhs_type, TypeRef{ctx.builtin_types().get(IntKind::Int)}};
  else return binary_operand_types(op, lhs_type, rhs_type, ctx.types(), ctx.builtin_types());
}

} // namespace

std::expected<Expression, ParseError> apply_binary_operator(expr::BinaryOp op, const Token &token,
                                                            const Expression &lhs, const Expression &rhs,
                                                            CompileContext &ctx) {
  const auto decayed_lhs = decay(lhs, ctx);
  const auto decayed_rhs = decay(rhs, ctx);
  const bool is_equality = is_equality_operator(op);
  const auto lhs_operand = is_equality ? convert_null_pointer(decayed_lhs, decayed_rhs.type.type, ctx) : decayed_lhs;
  const auto rhs_operand = is_equality ? convert_null_pointer(decayed_rhs, decayed_lhs.type.type, ctx) : decayed_rhs;
  const auto types = chosen_operand_types(op, lhs_operand, rhs_operand, ctx);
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
