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

namespace pepp::tc::c {

// Returns the shared Eof token that readers report past the end of a token array.
const Token &eof_token();
// Returns the token at an index, or Eof past the end of the tokens.
const Token &token_at(std::span<const Token> tokens, std::size_t i);

enum class CommaHandling { Keep, Stop };
enum class BalancedStop { Comma, RParen, Exhausted };

struct BalancedPrefix {
  std::span<const Token> tokens;
  BalancedStop stop;
};

// Returns the prefix before the first top-level ')' or, when requested, ','.
BalancedPrefix scan_balanced_prefix(std::span<const Token> tokens, CommaHandling commas);

// Copy the text into the arena and return a view of the copy, valid until the arena resets or is destroyed.
std::string_view copy_to_arena(bts::ObjectArena &arena, std::string_view text);
// Copy the leading flags with the location. The caller selects the expansion.
void set_replacement_site(Token &tok, const Token &replaced, ExpansionID expansion);
// Returns an integer token that replaces a given token and inherits its location.
Token *make_synthetic_int(bts::ObjectArena &arena, const Token &replaced, i64 value);
// Returns a punctuator token that replaces a given token and inherits its location.
Token *make_synthetic_punct(bts::ObjectArena &arena, const Token &replaced, Punct punct);
// Returns a string literal token for text that replaces a given token and inherits its location.
Token *make_synthetic_string(bts::ObjectArena &arena, const Token &replaced, std::string_view text);

} // namespace pepp::tc::c
