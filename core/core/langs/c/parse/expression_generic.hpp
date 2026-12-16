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
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// <generic-selection> ::=
//     '_Generic' '(' <assignment-expression> ',' <generic-association> (',' <generic-association>)* ')' (C23 6.5.1.1)
// <generic-association> ::= (<type-name> | 'default') ':' <assignment-expression> (C23 6.5.1.1)
// Returns a generic selection, sited at the keyword. The next token must be the keyword.
std::expected<Expression, ParseError> read_generic_selection(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
