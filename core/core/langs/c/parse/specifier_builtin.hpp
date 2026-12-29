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
#include "core/integers.h"
#include "core/langs/c/parse/parser_error.hpp"

namespace pepp::tc::c {

enum class BuiltinKind : u8;
enum class LangStandard : u8;
enum class Keyword : u16;
enum class TypeSpecifier : u16;

// Returns true if the keyword selects a built-in type, alone or combined.
bool is_builtin_type_specifier(Keyword keyword);

class BuiltinTypeSpecifiers {
public:
  // Reject a keyword forbidden by the standard or conflicting with earlier specifiers.
  std::expected<void, ParseErrorCode> add(Keyword keyword, LangStandard standard);
  bool empty() const noexcept;
  // Returns int for an empty set, which callers must reject outside C89. Requires !is_bit_int().
  BuiltinKind kind() const;
  // Returns true if the set holds _BitInt, whose width the caller supplies.
  bool is_bit_int() const noexcept;
  // Returns true if the set holds unsigned.
  bool is_unsigned() const noexcept;

private:
  TypeSpecifier _specifiers{};
};

} // namespace pepp::tc::c
