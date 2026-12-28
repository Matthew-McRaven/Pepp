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
#include "core/langs/c/parse/expression_sizeof_alignof.hpp"
#include "core/langs/c/parse/expression_compound_literal.hpp"
#include "core/langs/c/parse/expression_unary.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns the size (for 'sizeof') or alignment (for 'alignof') of the type as a size_t expression sited at the keyword,
// or InvalidSizeOperand if the type has no size.
std::expected<Expression, ParseError> sizeof_alignof_expression(const Token &keyword, QualifiedType type,
                                                                const Expression *operand, CompileContext &ctx) {
  const auto object = object_layout(type.type, ctx.layout());
  // C23 6.5.3.4p1 rejects a function or an incomplete type.
  if (!object) return std::unexpected(error_at(ParseErrorCode::InvalidSizeOperand, keyword));
  const bool is_sizeof = keyword_at(keyword, ctx) == Keyword::Sizeof;
  const SizeofAlignofExpression node{is_sizeof ? SizeofAlignofOp::Sizeof : SizeofAlignofOp::Alignof, type, operand,
                                     is_sizeof ? object->size : object->align};
  return Expression{{ctx.builtin_types().size_type(), {}}, ValueCategory::RValue, keyword, node};
}

// Returns the 'sizeof' expression for an operand. Skipping decay yields the size of the whole array (C23 6.3.2.1p3).
// Rejects a bit-field (C23 6.5.3.4p1).
std::expected<Expression, ParseError> size_of_operand(const Token &keyword, const Expression &operand,
                                                      CompileContext &ctx) {
  if (source_bit_field(operand)) return std::unexpected(error_at(ParseErrorCode::SizeofTypeofBitField, keyword));
  else return sizeof_alignof_expression(keyword, operand.type, ctx.long_arena().make<Expression>(operand), ctx);
}

} // namespace

bool is_sizeof_alignof(const Token &token, const CompileContext &ctx) {
  const auto keyword = keyword_at(token, ctx);
  return keyword == Keyword::Sizeof || keyword == Keyword::Alignof;
}

std::expected<Expression, ParseError> parse_sizeof_alignof_expression(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  if (starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) {
    if (keyword_at(keyword, parser.ctx) == Keyword::Alignof) {
      const auto type = parse_parenthesized_type_name(parser);
      if (!type) return std::unexpected(type.error());
      else return sizeof_alignof_expression(keyword, *type, nullptr, parser.ctx);
    }
    const auto type_or_literal = parse_type_name_or_compound_literal(parser);
    if (!type_or_literal) return std::unexpected(type_or_literal.error());
    else if (const auto *literal = std::get_if<Expression>(&*type_or_literal))
      return size_of_operand(keyword, *literal, parser.ctx);
    else return sizeof_alignof_expression(keyword, std::get<QualifiedType>(*type_or_literal), nullptr, parser.ctx);
  } else if (keyword_at(keyword, parser.ctx) == Keyword::Alignof)
    // 'alignof' takes only a parenthesized type name (C23 6.5.3p1).
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedTypeName, parser.tokens));
  const auto operand = parse_unary_expression(parser);
  if (!operand) return operand;
  else return size_of_operand(keyword, *operand, parser.ctx);
}

} // namespace pepp::tc::c
