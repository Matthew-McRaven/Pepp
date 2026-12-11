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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#pragma once

#include <span>
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/lex/token_list.hpp"

namespace pepp::tc::c {

// Copies text into the arena, so the copy lives as long as the arena.
std::string_view copy_to_arena(bts::ObjectArena &arena, std::string_view text);

// Copies one token into an arena and clears its next link.
Token *clone_token(bts::ObjectArena &arena, const Token *tok);
// Copies tokens until a given stopping token or Eof, whichever comes first. The copy ends with a new Eof.
Token *clone_list(bts::ObjectArena &arena, const Token *tok, const Token *end = nullptr);
// Returns an Eof token located where a given token is, or at no location if that token is null.
Token *new_eof(bts::ObjectArena &arena, const Token *origin);
// Returns an integer token located where a given token is.
Token *make_synthetic_int(bts::ObjectArena &arena, const Token *origin, i64 value);
// Returns a string literal token for text, located where a given token is.
Token *make_synthetic_string(bts::ObjectArena &arena, const Token *origin, std::string_view text);

// Copies tokens into an arena as an Eof-terminated list.
// TODO: Delete once the preprocessor stops consuming token lists.
Token *to_list(bts::ObjectArena &arena, std::span<const Token> tokens);

// Returns the first token starting a line, or Eof.
Token *skip_line(Token *tok);

// A copied line, and the token where scanning resumes.
struct CopiedLine {
  Token *tokens;
  Token *next;
};
// Copies the rest of a line into an Eof-terminated list.
CopiedLine copy_line(bts::ObjectArena &arena, Token *tok);

} // namespace pepp::tc::c
