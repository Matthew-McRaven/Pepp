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

// Returns true if the next tokens are the given punctuator and a specifier keyword or typedef name. Consumes nothing.
bool starts_type_name_after(ParserTokens &tokens, Punct punct, const CompileContext &ctx,
                            const ScopedSymbolTable &symbols);

// Returns true if the next tokens are a '(' and a specifier keyword or typedef name. Consumes nothing.
bool starts_parenthesized_type_name(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols);

// <parenthesized-type-name> ::= '(' <type-name> ')' (C23 6.5.4)
// Returns the named type. The next token must be the '(' accepted by starts_parenthesized_type_name.
std::expected<QualifiedType, ParseError> read_parenthesized_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols);

// <type-name> ::= <specifier-qualifier-list> [<abstract-declarator>] (C23 6.7.7)
// Returns the type derived from the specifiers and the declarator. The buffer must hold a consumed token, as for
// read_declarator.
std::expected<QualifiedType, ParseError> read_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
