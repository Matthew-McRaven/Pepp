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
#include "core/langs/c/parse/primary_expression.hpp"
#include <variant>
#include "core/langs/c/lex/literal_int.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Returns the canonical type of an integer constant (C23 6.5.1p3).
TypeRef type_of(const IntLiteral &literal, CompileContext &ctx) {
  return std::visit([](const auto *type) { return TypeRef{type}; }, ctx.builtin_types().type_of(literal));
}

// Returns the integer constant denoted by a preprocessing number, or InvalidNumber. Only identifiers and string
// literals are lvalues (C23 6.5.1p2, p4).
std::expected<Expression, ParseError> integer_constant(const Token &token, CompileContext &ctx) {
  const auto literal = parse_int_literal(token.text, ctx.layout(), ctx.options());
  if (!literal)
    return std::unexpected(ParseError{.code = ParseErrorCode::InvalidNumber, .site = token, .quoted_text = token.text});
  else
    return Expression{
        ExpressionKind::IntegerConstant, {type_of(*literal, ctx), {}}, ValueCategory::RValue, token, literal->value};
}

} // namespace

std::expected<Expression, ParseError> read_primary_expression(ParserTokens &tokens, CompileContext &ctx) {
  const auto &token = tokens.peek();
  if (token.is_eof()) return std::unexpected(missing_syntax(ParseErrorCode::ExpectedExpression, tokens));
  else if (!token.is_category(CCategory::PPNum) || token.has_flag(CTokenFlag::Diagnosed))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedExpression, .site = token, .prefer_token_diagnostic = true});
  else return integer_constant(tokens.advance(), ctx);
}

} // namespace pepp::tc::c
