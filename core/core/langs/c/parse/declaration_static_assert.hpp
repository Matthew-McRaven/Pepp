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
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// <static_assert-declaration> ::=
//     ('static_assert' | '_Static_assert') '(' <constant-expression> [',' <string-literal>] ')' ';' (C23 6.7.11)
// Consume a static assertion starting at its keyword, declaring nothing. If the condition is zero, leave the ';' for
// recovery.
std::expected<void, ParseError> read_declaration_static_assert(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
