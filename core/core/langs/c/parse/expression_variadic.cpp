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

#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/builtin_function.hpp"
#include "core/langs/c/types/composite.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// <va-list> ::= <assignment-expression>
// Returns the operand, a modifiable lvalue of type va_list (C23 7.16p4).
const Expression *parse_va_list(ParserState &parser, const Token &keyword) {
  auto &ctx = parser.ctx;
  const auto list = parse_assignment_expression(parser);
  if (!is_modifiable_lvalue(list) || list.type.type != va_list_type(ctx.types(), ctx.builtin_types()))
    throw ParseError{ParseErrorCode::NotVaList, list.site, keyword.text};
  return ctx.long_arena().make<Expression>(list);
}

// <va-list> [',' <assignment-expression>]
// Returns the operand to initialize. Rejects a function without '...'.
VaStartExpression parse_va_start(ParserState &parser, const Token &keyword) {
  if (!parser.function_type || parser.function_type->prototype != Prototype::Variadic)
    throw ParseError{ParseErrorCode::VaStartInFixedFunction, keyword};
  const VaStartExpression node{parse_va_list(parser, keyword)};
  // Before C23, a program must pass the last parameter's name here. va_start never evaluates it (C23 7.16.1.4p4).
  if (match(parser.tokens, Punct::Comma)) parse_assignment_expression(parser);
  return node;
}

// <va-list> ',' <assignment-expression>
// Returns both operands, with the source converted to va_list.
VaCopyExpression parse_va_copy(ParserState &parser, const Token &keyword) {
  const auto *destination = parse_va_list(parser, keyword);
  expect_punct(parser.tokens, Punct::Comma);
  const auto operand = parse_assignment_expression(parser);
  const auto source = convert_for_assignment(operand, destination->type, parser.ctx);
  if (!source) throw ParseError{ParseErrorCode::InvalidAssignment, operand.site};
  return {destination, parser.ctx.long_arena().make<Expression>(*source)};
}

// Warn if the default argument promotions change the type, since no unnamed argument then has it (C23 7.16.1.1p2).
void check_promoted(TypeRef type, CompileContext &ctx, SourceSite site) {
  const auto promoted = default_argument_promotion(type, ctx.builtin_types());
  if (are_compatible(promoted, type, ctx.types(), ctx.builtin_types())) return;
  report_diagnostic(ctx, site, Severity::Warning,
                    fmt::format("'{}' is promoted to '{}' when passed through '...'",
                                to_string({type.canonical(), {}}, ctx.idents()),
                                to_string({promoted, {}}, ctx.idents())));
}

// <va-list> ',' <type-name>
// Returns an rvalue of the unqualified type.
Expression parse_va_arg(ParserState &parser, const Token &keyword) {
  VaArgExpression node{parse_va_list(parser, keyword)};
  expect_punct(parser.tokens, Punct::Comma);
  const SourceSite type_site = parser.tokens.peek();
  const auto name = parse_type_name(parser);
  const TypeRef type = name.type.type;
  node.typeof_operand = name.specifiers.typeof_operand;
  // No argument has an array type, so the behavior is undefined (C23 7.16.1.1p2), and cc chooses an error (3.4.3p2).
  if (!is_complete_object(type) || is_array(type)) throw ParseError{ParseErrorCode::InvalidVaArgType, type_site};
  check_promoted(type, parser.ctx, type_site);
  return Expression{{type, {}}, ValueCategory::RValue, keyword, node};
}

Expression void_expression(const Token &keyword, const ExpressionNode &node, CompileContext &ctx) {
  return Expression{{ctx.builtin_types().get(BuiltinKind::Void), {}}, ValueCategory::RValue, keyword, node};
}

} // namespace

Expression parse_variadic_builtin(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  const auto kind = keyword_at(keyword, parser.ctx);
  return parse_parenthesized(parser, [&] {
    if (kind == Keyword::VaArg) return parse_va_arg(parser, keyword);
    else if (kind == Keyword::VaStart) return void_expression(keyword, parse_va_start(parser, keyword), parser.ctx);
    else if (kind == Keyword::VaCopy) return void_expression(keyword, parse_va_copy(parser, keyword), parser.ctx);
    else return void_expression(keyword, VaEndExpression{parse_va_list(parser, keyword)}, parser.ctx);
  });
}

} // namespace pepp::tc::c
