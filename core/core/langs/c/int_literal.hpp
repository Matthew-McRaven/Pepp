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
#include "core/integers.h"
#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

// TODO: Drop BitIntType and the variant in IntLiteral once types are merged. A literal then holds the interned Type*.
// The type of a bit-precise integer constant (e.g., 3wb has type _BitInt(3)).
struct BitIntType {
  u16 width;
  bool is_unsigned;
  bool operator==(const BitIntType &) const = default;
};

// An integer constant, typed by the target and the C standard.
struct IntLiteral {
  // Values above 2^64 - 1 are rejected, even with a wb suffix.
  u64 value;
  std::variant<IntKind, BitIntType> type;

  bool is_unsigned() const noexcept;
};

// Why a preprocessing number is not a valid integer constant.
enum class IntLiteralError : u8 {
  // The text is a floating constant or some other pp-number.
  NotInteger,
  // A digit is missing, out of range for the base, or next to a misplaced separator.
  InvalidDigits,
  InvalidSuffix,
  // No type of the target can represent the value.
  TooLarge,
};

// Parse a preprocessing number as an integer constant, typed by the target's integer sizes and the C standard.
std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options) noexcept;

} // namespace pepp::tc::c
