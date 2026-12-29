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

#include <expected>
#include <string_view>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/lex/lexer_error.hpp"
#include "core/langs/c/lex/token_enum.hpp"

namespace pepp::bts {
class ObjectArena;
} // namespace pepp::bts

namespace pepp::tc::c {

// Returns the size in bytes of one code unit of a string literal or character constant.
u8 code_unit_size(LiteralEncoding enc, const DataLayout &layout) noexcept;

// Read a character constant (assuming initial quote has been consumed).
// Return its target bit pattern as an integer.
// Consume the closing quote (if present) while leave newlines for trivia.
std::expected<u64, LexError> read_char_value(std::string_view &body, LiteralEncoding enc,
                                            const DataLayout &layout) noexcept;

// Read after the opening quote through the closing quote or up to a newline or EOF. The arena owns the decoded bytes.
std::expected<std::string_view, LexError> read_string_value(std::string_view &body, LiteralEncoding enc,
                                                          const DataLayout &layout, bts::ObjectArena &arena);

} // namespace pepp::tc::c
