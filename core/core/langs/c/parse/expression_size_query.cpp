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
#include "core/langs/c/parse/expression_size_query.hpp"
#include "core/langs/c/parse/expression_unary.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns the size (for 'sizeof') or alignment (for 'alignof') of the type as a size_t expression sited at the keyword,
// or InvalidSizeOperand if the type has no size.
std::expected<Expression, ParseError> size_query(const Token &keyword, QualifiedType type, const Expression *operand,
                                                 CompileContext &ctx) {
  const auto object = object_layout(type.type, ctx.layout());
  if (!object)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::InvalidSizeOperand, .site = keyword, .quoted_text = keyword.text});
  const bool is_sizeof = keyword_at(keyword, ctx) == Keyword::Sizeof;
  const SizeQueryExpression node{is_sizeof ? SizeQueryKind::Sizeof : SizeQueryKind::Alignof, type, operand,
                                 is_sizeof ? object->size : object->align};
  return Expression{{ctx.builtin_types().size_type(), {}}, ValueCategory::RValue, keyword, node};
}

// Returns the type of a parenthesized type name, or ExpectedRightParen if the ')' is missing. Any other error comes
// from the type name. The next token must be the '(' accepted by starts_parenthesized_type_name.
std::expected<QualifiedType, ParseError> read_parenthesized_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols) {
  tokens.advance();
  const auto type = read_type_name(tokens, ctx, symbols);
  if (!type) return type;
  else if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else return type;
}

} // namespace

bool is_size_query(const Token &token, const CompileContext &ctx) {
  const auto keyword = keyword_at(token, ctx);
  return keyword == Keyword::Sizeof || keyword == Keyword::Alignof;
}

std::expected<Expression, ParseError> read_size_query_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols) {
  const Token &keyword = tokens.advance();
  if (starts_parenthesized_type_name(tokens, ctx, symbols)) {
    const auto type = read_parenthesized_type_name(tokens, ctx, symbols);
    if (!type) return std::unexpected(type.error());
    else return size_query(keyword, *type, nullptr, ctx);
  } else if (keyword_at(keyword, ctx) == Keyword::Alignof)
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedTypeName, tokens));
  const auto operand = read_unary_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  else return size_query(keyword, operand->type, ctx.long_arena().make<Expression>(*operand), ctx);
}

} // namespace pepp::tc::c
