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
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// Returns true if the next tokens are a '(' and a specifier keyword or typedef name. Consumes nothing.
bool starts_parenthesized_type_name(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols);

// Read a '(', a type name and a ')', and return the type. Return ExpectedRightParen if the ')' is missing. Any other
// error comes from the type name. The next token must be the '(' accepted by starts_parenthesized_type_name.
std::expected<QualifiedType, ParseError> read_parenthesized_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols);

// <type-name> ::= <specifier>+ [<abstract-declarator>] (C23 6.7.7)
// Read specifiers and an optional abstract declarator, and return the type derived from them. Return StorageInTypeName
// for a storage-class specifier, since a type name takes only a specifier-qualifier-list (C23 6.7.7p1), and
// NameInTypeName for a declared name. The buffer must hold a consumed token, as for read_declarator.
std::expected<QualifiedType, ParseError> read_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
