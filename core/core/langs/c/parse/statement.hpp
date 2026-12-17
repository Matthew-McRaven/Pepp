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
#include "core/langs/c/ast/statement.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// <statement> ::= <labeled-statement> | <unlabeled-statement> (C23 6.8p1)
// Returns the statement, or an error for a declaration or an unsupported statement. The buffer must hold a consumed
// token.
// TODO: read named labels and the 'goto' statement.
std::expected<Statement, ParseError> read_statement(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, const FunctionScopeInfo &function);

// <secondary-block> ::= <statement> (C23 6.8p1)
// Reads the statement in its own scope (C23 6.8p3) and returns it, stored in the long arena. The buffer must hold a
// consumed token.
std::expected<const Statement *, ParseError> read_secondary_block(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols,
                                                                  const FunctionScopeInfo &function);

// <expression> (C23 6.5.17)
// Returns the controlling expression as an rvalue, or an error for a non-scalar type (C23 6.8.4.1p1, 6.8.5p2). The
// buffer must hold a consumed token.
std::expected<Expression, ParseError> read_controlling_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
