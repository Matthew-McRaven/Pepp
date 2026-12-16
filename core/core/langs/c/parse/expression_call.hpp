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

// <postfix-expression> '(' [<argument-expression-list>] ')' (C23 6.5.2)
// Read the argument list after a called expression and build the call, sited at its '('. Convert the called expression
// to an rvalue. Convert each argument to its parameter type as simple assignment does, or by the default argument
// promotions if it has no parameter (C23 6.5.2.2p6). Return NotCallable at the '(' unless the expression has function
// or pointer-to-function type (C23 6.3.2.1p4, 6.5.2.2p1). Return TooFewArguments at the ')' or TooManyArguments at the
// first extra argument unless the count agrees with the prototype (C23 6.5.2.2p2), and InvalidArgument at an argument
// with no valid conversion. Return ExpectedRightParen if the ')' is missing. Any other error comes from reading an
// argument. The next token must be the '('.
std::expected<Expression, ParseError> read_call(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const Expression &callee);

} // namespace pepp::tc::c
