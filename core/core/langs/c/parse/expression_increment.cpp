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
#include "core/langs/c/parse/expression_increment.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_unary.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Returns the rvalue that increments or decrements the operand, or NotAssignable or InvalidOperand sited at the
// operator.
std::expected<Expression, ParseError> apply_increment(IncrementOp op, const Token &token,
                                                      const Expression &operand, CompileContext &ctx) {
  // The operand must be a modifiable lvalue (C23 6.5.2.4p1, 6.5.3.1p1).
  if (!is_modifiable_lvalue(operand))
    return std::unexpected(ParseError{.code = ParseErrorCode::NotAssignable, .site = token});
  // Type the update as 'E += 1' or 'E -= 1', with int as the appropriate type of the 1 (C23 6.5.2.4p2, p3, 6.5.3.1p2,
  // p3).
  const TypeRef one{ctx.builtin_types().get(IntKind::Int)};
  const auto types = compound_assignment_types(binary_op(op), bit_field_promoted_type(operand, ctx), one, ctx.types(),
                                               ctx.builtin_types());
  if (!types) return std::unexpected(error_at(ParseErrorCode::InvalidOperand, token));
  const IncrementExpression node{op, ctx.long_arena().make<Expression>(operand), types->lhs, types->result};
  return Expression{{operand.type.type, {}}, ValueCategory::RValue, token, node};
}

} // namespace

std::expected<Expression, ParseError> read_prefix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols) {
  const Token &token = tokens.advance();
  const auto operand = read_unary_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  const auto op = token.is_punct(Punct::Plus2) ? IncrementOp::PrefixIncrement : IncrementOp::PrefixDecrement;
  return apply_increment(op, token, *operand, ctx);
}

std::expected<Expression, ParseError> read_postfix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                             const Expression &operand) {
  const Token &token = tokens.advance();
  const auto op = token.is_punct(Punct::Plus2) ? IncrementOp::PostfixIncrement : IncrementOp::PostfixDecrement;
  return apply_increment(op, token, operand, ctx);
}

} // namespace pepp::tc::c
