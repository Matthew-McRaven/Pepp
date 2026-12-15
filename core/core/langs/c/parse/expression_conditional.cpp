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
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/expression_binary.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the rvalue of a conditional operation with its second and third operands converted to their common type, or
// InvalidCondition or InvalidConditionalOperands at the '?'.
std::expected<Expression, ParseError> apply_conditional(const Token &question, const Expression &condition,
                                                        const Expression &when_true, const Expression &when_false,
                                                        CompileContext &ctx) {
  const auto type =
      conditional_result_type(condition.type.type, when_true.type.type, when_false.type.type, ctx.builtin_types());
  if (!type) {
    const auto code = type.error() == ConditionalError::Condition ? ParseErrorCode::InvalidCondition
                                                                  : ParseErrorCode::InvalidConditionalOperands;
    return std::unexpected(ParseError{.code = code, .site = question});
  }
  auto &arena = ctx.long_arena();
  const ConditionalExpression node{arena.make<Expression>(convert_implicitly(condition, condition.type.type, ctx)),
                                   arena.make<Expression>(convert_implicitly(when_true, *type, ctx)),
                                   arena.make<Expression>(convert_implicitly(when_false, *type, ctx))};
  return Expression{{*type, {}}, ValueCategory::RValue, question, node};
}

} // namespace

std::expected<Expression, ParseError> read_conditional_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  const ScopedSymbolTable &symbols) {
  const auto condition = read_binary_expression(tokens, ctx, symbols);
  if (!condition || !next_is(tokens, Punct::QMark)) return condition;
  const Token &question = tokens.advance();
  // TODO: read the middle operand as an expression (C23 6.5.15p1) once the comma operator exists.
  const auto when_true = read_assignment_expression(tokens, ctx, symbols);
  if (!when_true) return when_true;
  else if (const auto colon = read_punct(tokens, Punct::Colon, ParseErrorCode::ExpectedColon); !colon)
    return std::unexpected(colon.error());
  const auto when_false = read_conditional_expression(tokens, ctx, symbols);
  if (!when_false) return when_false;
  else return apply_conditional(question, *condition, *when_true, *when_false, ctx);
}

} // namespace pepp::tc::c
