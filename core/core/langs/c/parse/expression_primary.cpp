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
#include "core/langs/c/parse/expression_primary.hpp"
#include <variant>
#include <vector>
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/lex/literal_float.hpp"
#include "core/langs/c/lex/literal_int.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/expression_generic.hpp"
#include "core/langs/c/parse/string_run.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Returns the canonical type of an integer constant (C23 6.4.4.1p6).
TypeRef type_of(const IntLiteral &literal, CompileContext &ctx) {
  return std::visit([](const auto *type) { return TypeRef{type}; }, ctx.builtin_types().type_of(literal));
}

// Returns the type of a character constant (C23 6.4.4.4p11-p15).
const BuiltinType *character_type(LiteralEncoding encoding, const BuiltinTypes &types) {
  return encoding == LiteralEncoding::None ? types.get(IntKind::Int) : types.code_unit_type(encoding);
}

// Returns the error for a malformed floating constant, located at the invalid suffix if there is one.
ParseError float_error(const Token &token, const FloatLiteralError &error) {
  switch (error.code) {
  case FloatLiteralErrorCode::InvalidDigits: return error_at(ParseErrorCode::InvalidNumber, token);
  case FloatLiteralErrorCode::InvalidSuffix:
    return {.code = ParseErrorCode::InvalidFloatSuffix,
            .site = site_from_offset(token, error.offset),
            .quoted_text = token.text.substr(error.offset)};
  case FloatLiteralErrorCode::OutOfRange: return error_at(ParseErrorCode::FloatOutOfRange, token);
  case FloatLiteralErrorCode::UnsupportedFormat: return {.code = ParseErrorCode::UnsupportedFloatFormat, .site = token};
  }
  PEPP_UNREACHABLE();
}

// Returns the floating constant denoted by a preprocessing number, or an error if it is malformed.
std::expected<Expression, ParseError> float_constant(const Token &token, CompileContext &ctx) {
  const auto literal = parse_float_literal(token.text, ctx.layout(), ctx.options());
  if (!literal) return std::unexpected(float_error(token, literal.error()));
  const QualifiedType type{ctx.builtin_types().get(literal->kind), {}};
  return Expression{type, ValueCategory::RValue, token, FloatConstant{literal->value}};
}

// Returns the integer or floating constant denoted by a preprocessing number, or an error if it is malformed.
std::expected<Expression, ParseError> number_constant(const Token &token, CompileContext &ctx) {
  const auto literal = parse_int_literal(token.text, ctx.layout(), ctx.options());
  if (literal)
    return Expression{{type_of(*literal, ctx), {}}, ValueCategory::RValue, token, IntegerConstant{literal->value}};
  else if (literal.error() == IntLiteralError::NotInteger) return float_constant(token, ctx);
  else return std::unexpected(error_at(ParseErrorCode::InvalidNumber, token));
}

// Returns an expression that refers to the entity declared for the token's name.
Expression reference_to(QualifiedType type, ValueCategory category, const Token &token,
                        const OrdinaryIdentifier &identifier) {
  const auto *object = std::get_if<ObjectName>(&identifier);
  const IdentifierReference node{token.ident_id(), entity_of(identifier),
                                 object ? object->duration : StorageDuration::Static,
                                 object ? object->named_constant : nullptr};
  return {type, category, token, node};
}

bool is_predefined_constant(std::optional<Keyword> keyword) noexcept {
  return keyword == Keyword::False || keyword == Keyword::True || keyword == Keyword::Nullptr;
}

// Returns the constant for a keyword accepted by is_predefined_constant (C23 6.4.4.5p3, p4).
Expression predefined_constant(const Token &token, Keyword keyword, CompileContext &ctx) {
  const auto &builtins = ctx.builtin_types();
  if (keyword == Keyword::Nullptr)
    return {{builtins.get(BuiltinKind::NullPtr), {}}, ValueCategory::RValue, token, NullptrConstant{}};
  else
    return {
        {builtins.get(BuiltinKind::Bool), {}}, ValueCategory::RValue, token, IntegerConstant{keyword == Keyword::True}};
}

// Types a character constant by its prefix. The lexer already decoded the value for the target.
Expression character_constant(const Token &token, CompileContext &ctx) {
  const QualifiedType type{character_type(token.encoding(), ctx.builtin_types()), {}};
  return {type, ValueCategory::RValue, token, IntegerConstant{token.value}};
}

// Consume the adjacent string literals and return one lvalue array of their code units, ending with a zero unit (C23
// 6.5.1p4, 6.4.5p6).
std::expected<Expression, ParseError> string_literal(ParserTokens &tokens, CompileContext &ctx) {
  const auto run = join_string_literals(parse_string_literals(tokens, ctx), ctx);
  if (!run) return std::unexpected(run.error());
  const QualifiedType element{ctx.builtin_types().code_unit_type(run->encoding), {}};
  const auto count = run->bytes.size() / code_unit_size(run->encoding, ctx.layout());
  // A code unit type is complete, so array_of always succeeds.
  const QualifiedType type{*ctx.types().array_of(element, count), {}};
  return Expression{type, ValueCategory::LValue, run->site, StringLiteral{run->bytes, element.type}};
}

// Replace the next token, an #embed resource, with one integer constant per byte, separated by ',' (C23 6.10.3.1p6,
// p7).
void expand_embed(ParserState &parser) {
  const Token &embed = parser.tokens.peek();
  auto &arena = parser.ctx.short_arena();
  std::vector<Token *> constants;
  for (const char byte : embed.decoded_str) {
    if (!constants.empty()) constants.push_back(make_synthetic_punct(arena, embed, Punct::Comma));
    constants.push_back(make_synthetic_int(arena, embed, static_cast<u8>(byte)));
  }
  parser.tokens.split(0, constants);
}

// Returns a reference to the identifier's object or function, or an rvalue for its enumeration constant. Rejects an
// undeclared identifier, a typedef name (C23 6.5.1p1) and an underspecified identifier inside its own initializer
// (C23 6.2.1p7).
std::expected<Expression, ParseError> identifier_reference(const Token &token, const ScopedSymbolTable &symbols) {
  const auto *identifier = symbols.lookup(token.ident_id());
  if (!identifier) return std::unexpected(error_at(ParseErrorCode::UnknownIdentifier, token));
  else if (const auto *object = std::get_if<ObjectName>(identifier); object && object->in_own_initializer)
    return std::unexpected(error_at(ParseErrorCode::AppearsInOwnInitializer, token));
  else if (object) return reference_to(object->type, ValueCategory::LValue, token, *identifier);
  else if (const auto *function = std::get_if<FunctionName>(identifier))
    return reference_to(function->type, ValueCategory::FunctionDesignator, token, *identifier);
  else if (const auto *constant = std::get_if<EnumerationConstantName>(identifier))
    return Expression{constant->type, ValueCategory::RValue, token,
                      EnumerationConstant{token.ident_id(), constant->value}};
  else return std::unexpected(error_at(ParseErrorCode::TypedefAsExpression, token));
}

// Returns the parenthesized expression (C23 6.5.1p5), or ExpectedRightParen if the ')' is missing. Any other error
// comes from the inner expression.
std::expected<Expression, ParseError> parenthesized_expression(ParserState &parser) {
  const SourceSite open = parser.tokens.peek();
  const auto inner = parse_parenthesized(parser.tokens, [&] { return parse_expression(parser); });
  if (!inner) return inner;
  const ParenthesizedExpression node{parser.ctx.long_arena().make<Expression>(*inner)};
  return Expression{inner->type, inner->category, open, node};
}

} // namespace

std::expected<Expression, ParseError> parse_primary_expression(ParserState &parser) {
  const auto &token = parser.tokens.peek();
  const bool is_diagnosed = token.has_flag(CTokenFlag::Diagnosed);
  const auto keyword = keyword_at(token, parser.ctx);
  if (token.is_eof()) return std::unexpected(missing_syntax(ParseErrorCode::ExpectedExpression, parser.tokens));
  else if (!is_diagnosed && token.is_punct(Punct::LParen)) return parenthesized_expression(parser);
  else if (!is_diagnosed && token.is_category(CCategory::PPNum))
    return number_constant(parser.tokens.advance(), parser.ctx);
  else if (!is_diagnosed && token.category == lex::TokenCategory::Char)
    return character_constant(parser.tokens.advance(), parser.ctx);
  else if (!is_diagnosed && token.is_category(CCategory::Embed)) {
    expand_embed(parser);
    return parse_primary_expression(parser);
  } else if (next_is_string(parser.tokens)) return string_literal(parser.tokens, parser.ctx);
  else if (!is_diagnosed && keyword == Keyword::Generic) return parse_generic_selection(parser);
  else if (!is_diagnosed && is_predefined_constant(keyword))
    return predefined_constant(parser.tokens.advance(), *keyword, parser.ctx);
  // Consume even an undeclared identifier or a typedef name, since recovery would start a new declaration at an
  // unconsumed typedef name.
  else if (!is_diagnosed && token.category == lex::TokenCategory::Ident && !keyword)
    return identifier_reference(parser.tokens.advance(), parser.symbols);
  // Leave any other token unconsumed for recovery.
  else
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedExpression, .site = token, .prefer_token_diagnostic = true});
}

} // namespace pepp::tc::c
