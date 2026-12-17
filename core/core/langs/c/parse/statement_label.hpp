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

// Returns true if the next tokens start a <label> (C23 6.8.1p1). Consumes nothing.
bool starts_label(ParserTokens &tokens, const CompileContext &ctx);

// <labeled-statement> ::= <label> <statement> (C23 6.8.1)
// Returns the label with its statement. The next tokens must start a label.
std::expected<Statement, ParseError> read_labeled_statement(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const FunctionScopeInfo &function);

// <block-item> ::= <label> (C23 6.8.2)
// Returns the label with the statement after it, or with no statement when a declaration or '}' follows, which is an
// error before C23. The next tokens must start a label.
std::expected<Statement, ParseError> read_block_item_label(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols,
                                                           const FunctionScopeInfo &function);

} // namespace pepp::tc::c
