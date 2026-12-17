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
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// <function-body> ::= <compound-statement> (C23 6.9.1)
// Read the body with the identifiers and tags of the prototype scope visible, and store it in the definition. The
// declaration must have a function type, and the next token must be the '{'.
std::expected<void, ParseError> read_function_body(ParserTokens &tokens, CompileContext &ctx,
                                                   ScopedSymbolTable &symbols, Declaration &function,
                                                   const ScopeDeclarations &prototype_scope);

} // namespace pepp::tc::c
