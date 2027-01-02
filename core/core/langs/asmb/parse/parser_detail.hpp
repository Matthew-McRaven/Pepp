/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/compile/source/location.hpp"
#include "core/langs/asmb/parse/lexer.hpp"

// Only the assemblers' parser*.cpp files may include this header.
namespace pepp::tc::asmb {
class Context;

// Consume a newline or the end of input, and return false without consuming anything if neither is next.
bool match_line_end(Tokens &tokens);
// Consume a line marker (e.g., # 7 "a.c" 1) and renumber the lines after it, or consume nothing and return false.
bool match_line_marker(Tokens &tokens, const Lexer &lexer, Context &ctx);
// True if the buffer holds unread tokens or the lexer holds unread text.
bool input_remains(const Tokens &tokens, const Lexer &lexer);
// The interval spanned by the tokens consumed since the last release().
support::LocationInterval matched_interval(const Tokens &tokens);

} // namespace pepp::tc::asmb
