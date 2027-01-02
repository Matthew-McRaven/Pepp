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
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns the size (for 'sizeof') or alignment (for 'alignof') of the type as a size_t expression sited at the keyword.
Expression sizeof_alignof_expression(const Token &keyword, QualifiedType type, const Expression *operand,
                                     const Expression *typeof_operand, CompileContext &ctx) {
  // C23 6.5.3.4p1 rejects a function or an incomplete type.
  if (!is_complete_object(type.type)) throw error_at(ParseErrorCode::InvalidSizeOperand, keyword);
  const bool is_sizeof = keyword_at(keyword, ctx) == Keyword::Sizeof;
  const auto object = object_layout(type.type, ctx.layout());
  if (is_sizeof && object == std::unexpected(LayoutError::TooLarge))
    throw error_at(ParseErrorCode::InvalidSizeOperand, keyword);
  SizeofAlignofExpression node{
      is_sizeof ? SizeofAlignofOp::Sizeof : SizeofAlignofOp::Alignof, type, operand, {}, typeof_operand};
  if (!is_sizeof) node.value = type_alignment(type.type, ctx.layout());
  else if (object) node.value = object->size;
  return Expression{{ctx.builtin_types().size_type(), {}}, ValueCategory::RValue, keyword, node};
}

// Returns the 'sizeof' expression for an operand. Skipping decay yields the size of the whole array (C23 6.3.2.1p3).
// Rejects a bit-field (C23 6.5.3.4p1).
Expression size_of_operand(const Token &keyword, const Expression &operand, CompileContext &ctx) {
  if (source_bit_field(operand)) throw error_at(ParseErrorCode::SizeofTypeofBitField, keyword);
  else
    return sizeof_alignof_expression(keyword, operand.type, ctx.long_arena().make<Expression>(operand), nullptr, ctx);
}

// Returns the 'sizeof' or 'alignof' expression, keeping the uses of functions in its operand. The next token must be
// the keyword.
Expression parse_keyword_and_operand(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  if (starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) {
    if (keyword_at(keyword, parser.ctx) == Keyword::Alignof) {
      // The operand of alignof is not evaluated (C23 6.5.3.4p3).
      const auto type = parse_parenthesized_type_name(parser).type;
      return sizeof_alignof_expression(keyword, type, nullptr, nullptr, parser.ctx);
    }
    const auto type_or_literal = parse_type_name_or_compound_literal(parser);
    if (const auto *literal = std::get_if<Expression>(&type_or_literal))
      return size_of_operand(keyword, *literal, parser.ctx);
    const auto &name = std::get<TypeName>(type_or_literal);
    return sizeof_alignof_expression(keyword, name.type, nullptr, name.specifiers.typeof_operand, parser.ctx);
  } else if (keyword_at(keyword, parser.ctx) == Keyword::Alignof)
    // 'alignof' takes only a parenthesized type name (C23 6.5.3p1).
    throw missing_syntax(ParseErrorCode::ExpectedTypeName, parser.tokens);
  const auto operand = parse_unary_expression(parser);
  return size_of_operand(keyword, operand, parser.ctx);
}

} // namespace

bool is_sizeof_alignof(const Token &token, const CompileContext &ctx) {
  const auto keyword = keyword_at(token, ctx);
  return keyword == Keyword::Sizeof || keyword == Keyword::Alignof;
}

Expression parse_sizeof_alignof_expression(ParserState &parser) {
  const std::size_t use_count = parser.symbols.internal_function_uses().size();
  const Expression ret = parse_keyword_and_operand(parser);
  // C23 6.9p3 requires no definition of a function used in an operand of constant size.
  if (std::get<SizeofAlignofExpression>(ret.node).value) parser.symbols.truncate_internal_function_uses(use_count);
  return ret;
}

} // namespace pepp::tc::c
