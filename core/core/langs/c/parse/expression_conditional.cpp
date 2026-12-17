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
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_binary.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the rvalue of a conditional operation with its second and third operands converted to their common type, or
// InvalidCondition or InvalidConditionalOperands at the '?'.
std::expected<Expression, ParseError> apply_conditional(const Token &question, const Expression &condition,
                                                        const Expression &when_true, const Expression &when_false,
                                                        CompileContext &ctx) {
  const auto value = convert_to_rvalue(condition, ctx);
  const auto decayed_true = decay(when_true, ctx);
  const auto decayed_false = decay(when_false, ctx);
  const auto true_operand = convert_null_pointer(decayed_true, decayed_false.type.type, ctx);
  const auto false_operand = convert_null_pointer(decayed_false, decayed_true.type.type, ctx);
  const auto type = conditional_result_type(value.type.type, bit_field_promoted_type(true_operand, ctx),
                                            bit_field_promoted_type(false_operand, ctx), ctx.types(),
                                            ctx.builtin_types());
  if (!type) {
    const auto code = type.error() == ConditionalError::Condition ? ParseErrorCode::InvalidCondition
                                                                  : ParseErrorCode::InvalidConditionalOperands;
    return std::unexpected(ParseError{.code = code, .site = question});
  }
  auto &arena = ctx.long_arena();
  const ConditionalExpression node{arena.make<Expression>(value),
                                   arena.make<Expression>(convert_implicitly(true_operand, *type, ctx)),
                                   arena.make<Expression>(convert_implicitly(false_operand, *type, ctx))};
  return Expression{{*type, {}}, ValueCategory::RValue, question, node};
}

} // namespace

std::expected<Expression, ParseError> read_conditional_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  const auto condition = read_binary_expression(tokens, ctx, symbols);
  if (!condition || !next_is(tokens, Punct::QMark)) return condition;
  const Token &question = tokens.advance();
  const auto when_true = read_comma_expression(tokens, ctx, symbols);
  if (!when_true) return when_true;
  else if (const auto colon = read_punct(tokens, Punct::Colon); !colon) return std::unexpected(colon.error());
  // Recurse, so that '?:' groups to the right (C23 6.5p3, 6.5.15p1).
  const auto when_false = read_conditional_expression(tokens, ctx, symbols);
  if (!when_false) return when_false;
  else return apply_conditional(question, *condition, *when_true, *when_false, ctx);
}

} // namespace pepp::tc::c
