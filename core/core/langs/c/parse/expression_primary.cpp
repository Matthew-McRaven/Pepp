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
#include <string>
#include <variant>
#include <vector>
#include "core/langs/c/lex/constant_floating.hpp"
#include "core/langs/c/lex/constant_integer.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/parse/adjacent_string_literals.hpp"
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/builtin_function.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Returns the canonical type of an integer constant (C23 6.4.4.1p6).
TypeRef type_of(const IntegerConstantValue &constant, CompileContext &ctx) {
  return std::visit([](const auto *type) { return TypeRef{type}; }, ctx.builtin_types().type_of(constant));
}

// Returns the type of a character constant (C23 6.4.4.4p11-p15).
const BuiltinType *character_type(LiteralEncoding encoding, const BuiltinTypes &types) {
  return encoding == LiteralEncoding::None ? types.get(IntKind::Int) : types.code_unit_type(encoding);
}

// Returns the error for a malformed floating constant, located at the invalid suffix if there is one.
ParseError float_error(const Token &token, const FloatingConstantError &error) {
  switch (error.code) {
  case FloatingConstantErrorCode::InvalidDigits: return error_at(ParseErrorCode::InvalidNumber, token);
  case FloatingConstantErrorCode::InvalidSuffix:
    return {ParseErrorCode::InvalidFloatSuffix, site_from_offset(token, error.offset), token.text.substr(error.offset)};
  case FloatingConstantErrorCode::OutOfRange: return error_at(ParseErrorCode::FloatOutOfRange, token);
  case FloatingConstantErrorCode::UnsupportedFormat: return {ParseErrorCode::UnsupportedFloatFormat, token};
  }
  PEPP_UNREACHABLE();
}

// Returns the floating constant denoted by a preprocessing number.
Expression float_constant(const Token &token, CompileContext &ctx) {
  const auto constant = parse_floating_constant(token.text, ctx.layout(), ctx.options());
  if (!constant) throw float_error(token, constant.error());
  const QualifiedType type{ctx.builtin_types().get(constant->kind), {}};
  return Expression{type, ValueCategory::RValue, token, FloatingConstant{constant->value}};
}

// Returns the integer or floating constant denoted by a preprocessing number.
Expression number_constant(const Token &token, CompileContext &ctx) {
  const auto constant = parse_integer_constant(token.text, ctx.layout(), ctx.options());
  if (constant)
    return Expression{{type_of(*constant, ctx), {}}, ValueCategory::RValue, token, IntegerConstant{constant->value}};
  else if (constant.error() == IntegerConstantError::NotInteger) return float_constant(token, ctx);
  else if (constant.error() == IntegerConstantError::TooLarge)
    throw error_at(ParseErrorCode::IntegerConstantTooLarge, token);
  else throw error_at(ParseErrorCode::InvalidNumber, token);
}

// Returns an expression at the token that refers to the entity declared for the name.
Expression reference_to(QualifiedType type, ValueCategory category, const Token &token, IdentID name,
                        const OrdinaryIdentifier &identifier) {
  const auto *object = std::get_if<ObjectName>(&identifier);
  const auto *function = std::get_if<FunctionName>(&identifier);
  const IdentifierReference node{.name = name,
                                 .entity = entity_of(identifier),
                                 .duration = object ? object->duration : StorageDuration::Static,
                                 .named_constant = object ? object->named_constant : nullptr,
                                 .is_noreturn = function && function->is_noreturn};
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

// Returns the lvalue array of the code units, ending with a zero unit (C23 6.5.1p4, 6.4.5p6).
Expression string_literal(const AdjacentStringLiterals &joined, CompileContext &ctx) {
  const QualifiedType element{ctx.builtin_types().code_unit_type(joined.encoding), {}};
  const auto count = joined.bytes.size() / code_unit_size(joined.encoding, ctx.layout());
  const QualifiedType type = derive_array_type({element, count}, joined.site, ctx);
  return Expression{type, ValueCategory::LValue, joined.site, StringLiteral{joined.bytes, element.type}};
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
  parser.tokens.replace_next(constants);
}

// Returns the array 'static const char __func__[] = "function-name";' (C23 6.4.2.2p1).
Expression create_function_name_array(IdentID function, SourceSite site, CompileContext &ctx) {
  std::string name(ctx.idents().text(function));
  name += '\0';
  const auto value = string_literal({ctx.long_arena().copy_text(name), LiteralEncoding::None, site}, ctx);
  const QualifiedType element{ctx.builtin_types().code_unit_type(LiteralEncoding::None), {.is_const = true}};
  const CompoundLiteral node{.initializer = ctx.long_arena().make<Initializer>(value),
                             .entity = ctx.next_entity_id(),
                             .duration = StorageDuration::Static,
                             .storage = StorageClass::Static,
                             .alignment = 0,
                             .named_constant = nullptr};
  return Expression{derive_array_type({element, name.size()}, site, ctx), ValueCategory::LValue, site, node};
}

// Returns the enclosing function's '__func__' array, created at its first use.
Expression function_name_reference(const Token &token, ParserState &parser) {
  if (!parser.function_name) throw error_at(ParseErrorCode::UnknownIdentifier, token);
  else if (!parser.function_name_array)
    parser.function_name_array =
        parser.ctx.long_arena().make<Expression>(create_function_name_array(parser.function_name, token, parser.ctx));
  Expression ret = *parser.function_name_array;
  ret.site = token;
  return ret;
}

// Returns the library function's entity, recorded in a closed block for later declarations to share (C23 6.2.2p2).
EntityID library_function_entity(IdentID name, const FunctionName &function, ScopedSymbolTable &symbols) {
  if (const auto *declared = symbols.lookup_external_scope(name)) return entity_of(*declared);
  const ParseScope block(symbols);
  symbols.declare(name, function);
  return function.entity;
}

// Returns the designator of the library function for a "__builtin_" name.
Expression library_function_reference(const Token &token, const BuiltinFunction &builtin, ParserState &parser) {
  auto &ctx = parser.ctx;
  const QualifiedType type{function_type_of(builtin, ctx.types(), ctx.builtin_types()), {}};
  const IdentID name = ctx.idents().intern(builtin.name);
  FunctionName function{.type = type,
                        .site = token,
                        .linkage = Linkage::External,
                        .entity = ctx.next_entity_id(),
                        .allows_inline_definition = true,
                        .is_noreturn = builtin.is_noreturn};
  function.entity = library_function_entity(name, function, parser.symbols);
  return reference_to(type, ValueCategory::FunctionDesignator, token, name, function);
}

// Returns a reference to the identifier's object or function, or an rvalue for its enumeration constant. Rejects a
// typedef name (C23 6.5.1p1), an underspecified identifier inside its own initializer (C23 6.2.1p7), and an undeclared
// identifier other than the "__builtin_" name of a library function.
Expression identifier_reference(const Token &token, ParserState &parser) {
  const auto *identifier = parser.symbols.lookup(token.ident_id());
  const auto *builtin = identifier ? nullptr : find_builtin_function(token.text);
  if (identifier) report_deprecated_use(parser, token, deprecated_attribute_of(*identifier));
  if (identifier && parser.inline_function && linkage_of(*identifier) == Linkage::Internal)
    parser.symbols.record_inline_static({parser.inline_function, token, token.ident_id()});
  if (builtin) return library_function_reference(token, *builtin, parser);
  else if (!identifier) throw error_at(ParseErrorCode::UnknownIdentifier, token);
  else if (const auto *object = std::get_if<ObjectName>(identifier); object && object->in_own_initializer)
    throw error_at(ParseErrorCode::AppearsInOwnInitializer, token);
  else if (object) return reference_to(object->type, ValueCategory::LValue, token, token.ident_id(), *identifier);
  else if (const auto *function = std::get_if<FunctionName>(identifier)) {
    if (function->linkage == Linkage::Internal) parser.symbols.record_internal_function_use(token.ident_id());
    return reference_to(function->type, ValueCategory::FunctionDesignator, token, token.ident_id(), *identifier);
  } else if (const auto *constant = std::get_if<EnumerationConstantName>(identifier))
    return Expression{constant->type, ValueCategory::RValue, token,
                      EnumerationConstant{token.ident_id(), constant->value}};
  else throw error_at(ParseErrorCode::TypedefAsExpression, token);
}

// '(' <expression> ')' (C23 6.5.1)
// Returns the parenthesized expression, sited at the '('.
Expression parse_parenthesized_expression(ParserState &parser) {
  const SourceSite open = parser.tokens.peek();
  const auto inner = parse_parenthesized(parser, [&] { return parse_expression(parser); });
  const ParenthesizedExpression node{parser.ctx.long_arena().make<Expression>(inner)};
  return Expression{inner.type, inner.category, open, node};
}

} // namespace

Expression parse_primary_expression(ParserState &parser) {
  const auto &token = parser.tokens.peek();
  const bool is_diagnosed = token.has_flag(TokenFlag::Diagnosed);
  const auto keyword = keyword_at(token, parser.ctx);
  if (next_is(parser.tokens, Punct::LParen)) return parse_parenthesized_expression(parser);
  else if (!is_diagnosed && token.is_category(Category::PPNumber))
    return number_constant(parser.tokens.advance(), parser.ctx);
  else if (!is_diagnosed && token.category == lex::TokenCategory::CharacterConstant)
    return character_constant(parser.tokens.advance(), parser.ctx);
  else if (next_is_embed(parser.tokens)) {
    expand_embed(parser);
    return parse_primary_expression(parser);
  } else if (next_is_string(parser.tokens))
    return string_literal(join_string_literals(parse_string_literals(parser.tokens, parser.ctx), parser.ctx),
                          parser.ctx);
  else if (!is_diagnosed && keyword == Keyword::Generic) return parse_generic_selection(parser);
  else if (!is_diagnosed && keyword && is_variadic_builtin(*keyword)) return parse_variadic_builtin(parser);
  else if (!is_diagnosed && keyword == Keyword::Offsetof) return parse_builtin_offsetof(parser);
  else if (!is_diagnosed && is_predefined_constant(keyword))
    return predefined_constant(parser.tokens.advance(), *keyword, parser.ctx);
  else if (!is_diagnosed && keyword == Keyword::Func) return function_name_reference(parser.tokens.advance(), parser);
  // Consume even an undeclared identifier or a typedef name, since recovery would start a new declaration at an
  // unconsumed typedef name.
  else if (next_is_name(parser.tokens, parser.ctx)) return identifier_reference(parser.tokens.advance(), parser);
  // Leave any other token unconsumed for recovery.
  else throw missing_syntax_at_next(ParseErrorCode::ExpectedExpression, parser.tokens);
}

} // namespace pepp::tc::c
