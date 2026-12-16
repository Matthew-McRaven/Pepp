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

// '_Generic' '(' <assignment-expression> ',' <generic-association> (',' <generic-association>)* ')' (C23 6.5.1.1p1)
// <generic-association> ::= (<type-name> | 'default') ':' <assignment-expression>
// Read a generic selection, sited at the keyword. The result has the type, value and category of the expression whose
// association type is compatible with the converted type of the controlling expression, otherwise of the 'default'
// association (C23 6.5.1.1p2 to p4). Return DuplicateDefaultAssociation at a second 'default',
// CompatibleAssociationTypes at a type compatible with an earlier one, IncompleteAssociationType or
// NonObjectAssociationType at a type that is not a complete object type, and NoMatchingAssociation at the controlling
// expression if nothing matches and there is no 'default'. Forward the error of a missing token, type name or
// expression. The next token must be the keyword.
std::expected<Expression, ParseError> read_generic_selection(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
