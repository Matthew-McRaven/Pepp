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

// 'goto' <identifier> ';' (C23 6.8.6)
// Returns the statement, and records the target label in the function. The next token must be the 'goto'.
std::expected<Statement, ParseError> parse_goto_statement(ParserTokens &tokens, const CompileContext &ctx,
                                                          const FunctionScopeInfo &function);

// 'break' ';' (C23 6.8.6)
// Returns the statement. The next token must be the 'break'.
std::expected<Statement, ParseError> parse_break_statement(ParserTokens &tokens, const FunctionScopeInfo &function);

// 'continue' ';' (C23 6.8.6)
// Returns the statement. The next token must be the 'continue'.
std::expected<Statement, ParseError> parse_continue_statement(ParserTokens &tokens, const FunctionScopeInfo &function);

} // namespace pepp::tc::c
