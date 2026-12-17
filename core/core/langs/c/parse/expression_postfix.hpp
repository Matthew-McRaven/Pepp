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

// <postfix-expression> ::= <primary-expression> <postfix-suffix>* (C23 6.5.2)
// <postfix-suffix> ::= '[' <expression> ']' | '(' [<argument-expression-list>] ')' | ('.' | '->') <identifier>
//                    | '++' | '--'
// Returns the primary expression with its suffixes applied from the left. The buffer must hold a consumed token, as for
// read_primary_expression.
std::expected<Expression, ParseError> read_postfix_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols);

// <postfix-suffix>* (C23 6.5.2)
// Returns the given expression with each following postfix suffix applied in turn, or the expression unchanged if none
// follows.
std::expected<Expression, ParseError> read_postfix_suffixes(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols, Expression operand);

} // namespace pepp::tc::c
