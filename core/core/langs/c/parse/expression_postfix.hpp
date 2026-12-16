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

// <postfix-expression> ::= <primary-expression> <postfix-suffix>*
// <postfix-suffix> ::= '[' <expression> ']' | '(' [<argument-expression-list>] ')' | '++' | '--'
// Read a primary expression followed by any number of subscripts, calls and increments (C23 6.5.2; see read_call and
// read_postfix_increment). Build each subscript as the indirection of the sum of its operands (C23 6.5.2.1p2), sited
// at its '['. Return InvalidSubscript at the '[' unless one operand is a pointer to a complete object type after array
// decay and the other has integer type (C23 6.5.2.1p1). Return ExpectedRightBracket if the ']' is missing. Return
// NotAssignable or InvalidOperand at a '++' or '--' (see read_postfix_increment). Any other error comes from reading an
// operand or argument. The buffer must hold a consumed token, as for read_primary_expression.
std::expected<Expression, ParseError> read_postfix_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
