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
#include "core/langs/c/parse/expression_cast.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_compound_literal.hpp"
#include "core/langs/c/parse/expression_unary.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the operand converted to the unqualified version of the type as an rvalue (C23 6.5.4p5), or InvalidCast at
// the '(' if the cast rules reject the conversion.
std::expected<Expression, ParseError> apply_cast(const SourceSite &open, QualifiedType type, const Expression &operand,
                                                 CompileContext &ctx) {
  const auto value = convert_to_rvalue(operand, ctx);
  if (!can_cast(type.type, value.type.type)) return std::unexpected(ParseError{ParseErrorCode::InvalidCast, open});
  const Conversion node{ctx.long_arena().make<Expression>(value), ConversionKind::Explicit};
  return Expression{{type.type, {}}, ValueCategory::RValue, open, node};
}

} // namespace

std::expected<Expression, ParseError> parse_cast_expression(ParserState &parser) {
  if (!starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) return parse_unary_expression(parser);
  const SourceSite open = parser.tokens.peek();
  const auto type_or_literal = parse_type_name_or_compound_literal(parser);
  if (!type_or_literal) return std::unexpected(type_or_literal.error());
  else if (const auto *literal = std::get_if<Expression>(&*type_or_literal)) return *literal;
  const auto operand = parse_cast_expression(parser);
  if (!operand) return operand;
  else return apply_cast(open, std::get<QualifiedType>(*type_or_literal), *operand, parser.ctx);
}

} // namespace pepp::tc::c
