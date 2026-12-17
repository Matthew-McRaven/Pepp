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

// 'while' '(' <expression> ')' <secondary-block> (C23 6.8.5)
// Returns the statement. The next token must be the 'while'.
std::expected<Statement, ParseError> read_while_statement(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols,
                                                          const FunctionScopeInfo &function);

// 'do' <secondary-block> 'while' '(' <expression> ')' ';' (C23 6.8.5)
// Returns the statement. The next token must be the 'do'.
std::expected<Statement, ParseError> read_do_statement(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const FunctionScopeInfo &function);

// 'for' '(' [<expression>] ';' [<expression>] ';' [<expression>] ')' <secondary-block> (C23 6.8.5)
// 'for' '(' <declaration> [<expression>] ';' [<expression>] ')' <secondary-block> (C23 6.8.5)
// Returns the statement. The next token must be the 'for'.
std::expected<Statement, ParseError> read_for_statement(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols, const FunctionScopeInfo &function);

} // namespace pepp::tc::c
