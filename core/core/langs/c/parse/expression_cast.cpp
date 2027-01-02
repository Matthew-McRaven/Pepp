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
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the operand converted to the unqualified version of the type (C23 6.5.4p5).
Expression apply_cast(const SourceSite &open, const TypeName &name, const Expression &operand, CompileContext &ctx) {
  const TypeRef type = name.type.type;
  const auto value = convert_to_rvalue(operand, ctx);
  if (!can_cast(type, value.type.type)) throw ParseError{ParseErrorCode::InvalidCast, open};
  const Conversion node{ctx.long_arena().make<Expression>(value), ConversionKind::Explicit,
                        name.specifiers.typeof_operand};
  return Expression{{type, {}}, ValueCategory::RValue, open, node};
}

} // namespace

Expression parse_cast_expression(ParserState &parser) {
  if (!starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) return parse_unary_expression(parser);
  const SourceSite open = parser.tokens.peek();
  const auto type_or_literal = parse_type_name_or_compound_literal(parser);
  if (const auto *literal = std::get_if<Expression>(&type_or_literal)) return *literal;
  const auto operand = parse_cast_expression(parser);
  return apply_cast(open, std::get<TypeName>(type_or_literal), operand, parser.ctx);
}

} // namespace pepp::tc::c
