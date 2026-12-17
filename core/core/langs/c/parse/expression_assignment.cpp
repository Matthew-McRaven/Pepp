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
#include "core/langs/c/parse/expression_assignment.hpp"
#include <optional>
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// A converted right operand. A compound assignment also sets the computation types, which are empty for '='.
struct AssignmentOperands {
  Expression value;
  TypeRef computation_lhs;
  TypeRef computation_result;
};

// Returns the converted right operand, with the computation types of a compound operator. Returns InvalidAssignment at
// the operator token if '=' rejects the operand types (C23 6.5.16.1p1), and InvalidOperands there if a compound
// operator does (C23 6.5.16.2p1, p2).
std::expected<AssignmentOperands, ParseError> convert_operands(std::optional<expr::BinaryOp> op, const Token &token,
                                                               const Expression &target, const Expression &value,
                                                               CompileContext &ctx) {
  if (!op) {
    const auto converted = convert_for_assignment(value, target.type, ctx);
    if (!converted) return std::unexpected(ParseError{.code = ParseErrorCode::InvalidAssignment, .site = token});
    else return AssignmentOperands{*converted, {}, {}};
  }
  const auto types = compound_assignment_types(*op, bit_field_promoted_type(target, ctx),
                                               bit_field_promoted_type(value, ctx), ctx.types(), ctx.builtin_types());
  if (!types) return std::unexpected(error_at(ParseErrorCode::InvalidOperands, token));
  // Convert the right operand to the right operand type of the binary operator (C23 6.5.16.2p4).
  return AssignmentOperands{convert_implicitly(value, types->rhs, ctx), types->lhs, types->result};
}

// Returns the rvalue of an assignment to the left operand, or NotAssignable, InvalidAssignment or InvalidOperands at
// the operator token.
std::expected<Expression, ParseError> apply_assignment(const Token &token, const Expression &target,
                                                       const Expression &value, CompileContext &ctx) {
  // The left operand must be a modifiable lvalue (C23 6.5.16p2).
  if (!is_modifiable_lvalue(target))
    return std::unexpected(ParseError{.code = ParseErrorCode::NotAssignable, .site = token});
  const auto op = compound_op_of(token);
  const auto operands = convert_operands(op, token, target, value, ctx);
  if (!operands) return std::unexpected(operands.error());
  auto &arena = ctx.long_arena();
  const AssignmentExpression node{op, arena.make<Expression>(target), arena.make<Expression>(operands->value),
                                  operands->computation_lhs, operands->computation_result};
  return Expression{{target.type.type, {}}, ValueCategory::RValue, token, node};
}

} // namespace

std::expected<Expression, ParseError> read_assignment_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols) {
  // Only a following operator distinguishes an assignment from a conditional expression, so read a conditional
  // expression first. apply_assignment rejects a non-lvalue.
  const auto target = read_conditional_expression(tokens, ctx, symbols);
  if (!target || !is_assignment_op(tokens.peek())) return target;
  const Token &token = tokens.advance();
  // Recurse, so that assignment groups to the right (C23 6.5p3, 6.5.16p1).
  const auto value = read_assignment_expression(tokens, ctx, symbols);
  if (!value) return value;
  else return apply_assignment(token, *target, *value, ctx);
}

} // namespace pepp::tc::c
