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
#include <expected>
#include <variant>
#include <vector>
#include "core/integers.h"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"

namespace pepp::tc::c {

// Returns a string literal with the type of the initialized array (C23 6.7.10p15, p16). If the size is unknown, the
// literal sets the bound. Rejects any other expression, an incompatible code unit type or an overlong literal, and
// reports the error at the caller's token. Callers must pass an array type.
std::expected<Expression, ParseError> convert_string_initializer(const Expression &value, QualifiedType type,
                                                                 const Token &token, CompileContext &ctx);

// Returns an error for the first scalar subobject with a non-constant initializer, or one not exactly representable in
// its type (C23 6.7.1p5). Each code unit of a string literal must be representable too. Callers must pass the converted
// initializer.
std::expected<void, ParseError> check_constexpr_initializer(const Initializer &initializer, QualifiedType type,
                                                            CompileContext &ctx);

// Returns the type completed with the bound set by the initializer (C23 6.7.10p15, p16, p23), or InvalidArrayBound at
// the reported token for an empty list (C23 6.7.10p4). Callers must pass an array of unknown size.
std::expected<QualifiedType, ParseError> complete_array_type(const Initializer &initializer, QualifiedType type,
                                                             const Token &start, CompileContext &ctx);

// Returns the named constant (C23 6.6p7) of a 'constexpr' object or compound literal. For an array, structure or
// union, checks each scalar subobject (C23 6.7.1p5) and returns the initializer. For a scalar, returns a constant
// expression of its value, or the empty list for '{}' (C23 6.7.10p11).
std::expected<Initializer, ParseError> make_named_constant(const Initializer &initializer, QualifiedType type,
                                                           CompileContext &ctx);

// The subscript of a '[' designator.
struct ArraySubscript {
  u64 value;
  SourceSite site;
};

// A '[' or '.' designator (C23 6.7.10p1).
struct Designator {
  // The site of the '[' or '.'.
  SourceSite site;
  // A nonnegative subscript, or the name of a member.
  std::variant<ArraySubscript, Token> target;
};

// An initializer read without the type of its object.
struct ParsedInitializer {
  // Empty unless a designation precedes the initializer.
  std::vector<Designator> designators;
  // The first token of the expression or of the '{', after any designation.
  Token start;
  // The expression, or the items of a braced list (none for '{}').
  std::variant<Expression, std::vector<ParsedInitializer>> value;
};

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// Returns the initializer unconverted, since no type is needed. Rejects '{}' before C23.
std::expected<ParsedInitializer, ParseError> read_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols);

// Reads an initializer like read_initializer, but returns an error at the caller's site if it declares a tag, which an
// underspecified declaration forbids (C23 6.7p5).
std::expected<ParsedInitializer, ParseError> read_initializer_without_tags(ParserTokens &tokens, CompileContext &ctx,
                                                                           ScopedSymbolTable &symbols,
                                                                           SourceSite site);

// Returns the initializer converted to the type of its object (C23 6.7.10). The object must be a scalar, an array or a
// complete structure or union.
std::expected<Initializer, ParseError> convert_parsed_initializer(const ParsedInitializer &parsed, QualifiedType type,
                                                                  StorageDuration duration, CompileContext &ctx);

// An object after initialization (C23 6.7.10).
struct InitializedObject {
  // The object's type, completed by the initializer if the object is an array of unknown size (C23 6.7.10p23).
  QualifiedType type;
  Initializer initializer;
  // The named constant (C23 6.6p7) of a 'constexpr' object. Null for any other object.
  const Initializer *named_constant = nullptr;
};

// Convert the initializer to the object's type (C23 6.7.10), complete an array of unknown size (C23 6.7.10p23), and
// for a 'constexpr' object make a named constant (C23 6.6p7) after checking every scalar subobject (C23 6.7.1p5).
// Callers must pass a 'constexpr' object's const-qualified type (C23 6.7.1p12) and its own storage duration (e.g.,
// Automatic for a block-scope 'constexpr' object).
std::expected<InitializedObject, ParseError> initialize_object(const ParsedInitializer &parsed, QualifiedType type,
                                                               StorageDuration duration,
                                                               const DeclarationProperties &properties,
                                                               CompileContext &ctx);

// Returns the unconverted expression of a scalar's initializer, with or without braces (C23 6.7.9p2, 6.7.10p12).
// Rejects '{}', a designator, a second '{' and an excess initializer.
std::expected<Expression, ParseError> scalar_initializer_expression(const ParsedInitializer &parsed);

} // namespace pepp::tc::c
