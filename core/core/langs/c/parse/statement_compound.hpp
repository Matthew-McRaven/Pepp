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

// <compound-statement> ::= '{' [<block-item-list>] '}' (C23 6.8.2)
// Returns the statements between the braces, reporting and omitting each failed item, or an error raised at EOF. The
// next token must be the '{', and callers open the block's scope.
std::expected<CompoundStatement, ParseError> read_compound_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                     ScopedSymbolTable &symbols,
                                                                     const FunctionScopeInfo &function);

// Returns true if the token starts a <declaration>, including a static assertion (C23 6.7p1).
bool starts_declaration(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols);

// <declaration> (C23 6.7)
// Returns a declaration statement, and adds its names to the innermost scope.
std::expected<Statement, ParseError> read_declaration_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
