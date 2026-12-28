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

#pragma once
#include <algorithm>
#include <catch/catch.hpp>
#include <concepts>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include "core/langs/c/parse/parser.hpp"

namespace c_parser_test {

using namespace pepp::tc;
using namespace pepp::tc::c;
using enum ParseErrorCode;

inline TranslationUnit parse_source(CompileContext &ctx, std::string source) {
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", std::move(source)));
  return Parser(ctx, pp).parse_translation_unit();
}

// Returns the declaration with the name. The test fails if none exists.
inline const Declaration &find_declaration(CompileContext &ctx, const TranslationUnit &unit, std::string_view name) {
  const auto found = std::ranges::find_if(
      unit.declarations, [&](const Declaration &declaration) { return ctx.idents().text(declaration.name) == name; });
  REQUIRE(found != unit.declarations.end());
  return *found;
}

// The statement must be a DeclarationStatement.
inline std::span<const Declaration> declarations_in(const Statement &statement) {
  return std::get<DeclarationStatement>(statement.node).declarations;
}

// Returns the declaration's initializer expression. The test fails if the initializer is missing or is a list.
inline const Expression &initializer_of(const Declaration &declaration) {
  REQUIRE(declaration.initializer);
  return std::get<Expression>(*declaration.initializer);
}

// Returns a list as "{<index>:<initializer>,...}", an integer constant as its value, a string literal as its nonzero
// bytes in quotes, an #embed run as its bytes in angle brackets, and any other expression as "?".
inline std::string initializer_text(const Initializer &initializer) {
  if (const auto *list = std::get_if<InitializerList>(&initializer)) {
    std::string text = "{";
    for (const auto &element : list->elements) {
      if (text.size() > 1) text += ',';
      text += std::to_string(element.index) + ':' + initializer_text(element.value);
    }
    return text + '}';
  }
  const auto &node = std::get<Expression>(initializer).node;
  if (const auto *run = std::get_if<EmbedExpression>(&node)) return '<' + std::string{run->bytes} + '>';
  if (const auto *string = std::get_if<StringLiteral>(&node)) {
    std::string text{string->bytes};
    std::erase(text, '\0');
    return '"' + text + '"';
  }
  const auto *constant = std::get_if<IntegerConstant>(&node);
  return constant ? std::to_string(constant->value) : "?";
}

// Returns the operand of the 'sizeof' initializing the declaration, without the parentheses around it. A static
// initializer cannot read an object, but 'sizeof' does not evaluate its operand.
inline const Expression &sizeof_operand_of(const Declaration &declaration) {
  const auto &sizeof_expression = std::get<SizeofAlignofExpression>(initializer_of(declaration).node);
  REQUIRE(sizeof_expression.operand);
  return *std::get<ParenthesizedExpression>(sizeof_expression.operand->node).inner;
}

// Returns the operand of a conversion of any kind, or the expression itself.
inline const Expression &unconverted(const Expression &expression) {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  return conversion ? *conversion->operand : expression;
}

// Returns the operand of an implicit conversion, or the expression itself.
inline const Expression &ignore_implicit_conversion(const Expression &expression) {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  return conversion && conversion->kind == ConversionKind::Implicit ? *conversion->operand : expression;
}

// Returns the comma expression inside a parenthesized expression, which may carry a conversion.
inline const CommaExpression &comma_in_parentheses(const Expression &expression) {
  const auto &group = std::get<ParenthesizedExpression>(unconverted(expression).node);
  return std::get<CommaExpression>(group.inner->node);
}

// The message of an expected diagnostic, given as text or as the code of an error without quoted text.
struct ExpectedMessage {
  ExpectedMessage(ParseErrorCode code) : text(to_string(code)) {}
  ExpectedMessage(std::string text) : text(std::move(text)) {}

  std::string text;
};

// Fails the test unless the diagnostics carry exactly the messages, in source order.
template <std::convertible_to<ExpectedMessage>... Messages>
void check_messages(const CompileContext &ctx, const Messages &...messages) {
  REQUIRE(ctx.diagnostics().count() == sizeof...(messages));
  auto diagnostic = ctx.diagnostics().begin();
  for (const auto &expected : std::initializer_list<ExpectedMessage>{messages...})
    CHECK((diagnostic++)->second.message == expected.text);
}

// Parses the source for an RV32 target and checks its messages. Use it where a test checks nothing else.
template <std::convertible_to<ExpectedMessage>... Messages>
void check_messages(std::string source, const Messages &...messages) {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, std::move(source));
  check_messages(ctx, messages...);
}

} // namespace c_parser_test
