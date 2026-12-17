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

#include <span>
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// Skip a failed declaration or block item through its final ';' or '}'. Stop early at a specifier keyword or typedef
// name outside all brackets. Inside brackets, stop there only if a ';' outside all braces precedes it. At block scope,
// also skip each 'else' clause that follows, and stop before the closing '}'. Callers must pass the tokens consumed
// since the failed item began, and the buffer must still hold them.
void recover_declaration(ParserTokens &tokens, std::span<Token *const> consumed, const CompileContext &ctx,
                         const ScopedSymbolTable &symbols, ParseErrorCode code);

} // namespace pepp::tc::c
