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

// ('++' | '--') <unary-expression> (C23 6.5.3.1)
// Read a prefix increment or decrement, sited at the operator. The result is an rvalue of the operand's unqualified
// type. Return NotAssignable at the operator unless the operand is a modifiable lvalue, and InvalidOperand there
// unless '+=' or '-=' accepts its type and the value 1 (C23 6.5.3.1p1, p2). Any other error comes from reading the
// operand. The next token must be the '++' or '--'.
std::expected<Expression, ParseError> read_prefix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols);

// <postfix-expression> ('++' | '--') (C23 6.5.2.4)
// Read the '++' or '--' after an operand and build a postfix increment or decrement of it, sited at the operator. The
// result is an rvalue of the operand's unqualified type. Return NotAssignable unless the operand is a modifiable
// lvalue, and InvalidOperand unless '+=' or '-=' accepts its type and the value 1 (C23 6.5.2.4p1). The next token must
// be the '++' or '--'.
std::expected<Expression, ParseError> read_postfix_increment(ParserTokens &tokens, CompileContext &ctx,
                                                             const Expression &operand);

} // namespace pepp::tc::c
