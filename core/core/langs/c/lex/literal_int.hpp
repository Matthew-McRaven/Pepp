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
#include <variant>
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"
#include "core/langs/c/options.hpp"
#include "core/langs/c/types/bit_int.hpp"

namespace pepp::tc::c {

enum class IntLiteralError : u8 {
  // The text is a floating constant or some other pp-number.
  NotInteger,
  // A digit is missing, out of range for the base, or next to a misplaced separator.
  InvalidDigits,
  InvalidSuffix,
  // No type of the target can represent the value.
  TooLarge,
};

std::string_view to_string(IntLiteralError error) noexcept;

// An integer constant, typed by the target and the C standard.
struct IntLiteral {
  // At most 2^63 - 1 for a wb suffix without u.
  u64 value;
  // Preprocessing can inspect the type without interning it.
  std::variant<IntKind, BitIntType> type;

  bool is_unsigned() const noexcept;
};

// Parse a preprocessing number as a typed integer constant.
std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options);

} // namespace pepp::tc::c
