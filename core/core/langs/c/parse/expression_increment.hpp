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

// <unary-expression> ::= ('++' | '--') <unary-expression> (C23 6.5.3.1)
// Returns an rvalue prefix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
std::expected<Expression, ParseError> read_prefix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols);

// <postfix-expression> ::= <postfix-expression> ('++' | '--') (C23 6.5.2.4)
// Returns an rvalue postfix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
std::expected<Expression, ParseError> read_postfix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                             const Expression &operand);

} // namespace pepp::tc::c
