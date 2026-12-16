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
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"

namespace pepp::tc::c {

namespace {

// Returns a comma operation as an rvalue of the right operand's unqualified type, after lvalue conversion and decay
// (C23 6.5.17p2, 6.3.2.1p2 to p4). The left operand stays as written.
Expression apply_comma(const Token &comma, const Expression &lhs, const Expression &rhs, CompileContext &ctx) {
  auto &arena = ctx.long_arena();
  const auto value = convert_to_rvalue(rhs, ctx);
  const CommaExpression node{arena.make<Expression>(lhs), arena.make<Expression>(value)};
  return Expression{value.type, ValueCategory::RValue, comma, node};
}

} // namespace

std::expected<Expression, ParseError> read_comma_expression(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols) {
  // Make the result so far the left operand of each comma, so that commas group to the left (C23 6.5p3, 6.5.17p1).
  auto result = read_assignment_expression(tokens, ctx, symbols);
  while (result && next_is(tokens, Punct::Comma)) {
    const Token &comma = tokens.advance();
    const auto rhs = read_assignment_expression(tokens, ctx, symbols);
    if (!rhs) return rhs;
    else result = apply_comma(comma, *result, *rhs, ctx);
  }
  return result;
}

} // namespace pepp::tc::c
