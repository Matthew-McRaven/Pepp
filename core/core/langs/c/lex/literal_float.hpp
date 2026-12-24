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
#include <cstddef>
#include <expected>
#include <string_view>
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"
#include "core/langs/c/options.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

// A floating constant, typed by its suffix.
struct FloatLiteral {
  // The value rounded to the format of the type. A binary32 value widens exactly.
  double value;
  // One of Float, Double, or LongDouble.
  BuiltinKind kind;
};

enum class FloatLiteralErrorKind : u8 {
  // A digit is missing, a separator is misplaced, or the text is not a floating constant.
  InvalidDigits,
  InvalidSuffix,
  // The value is too large for the format of the type.
  OutOfRange,
  // The target format of the type is not binary32 or binary64.
  UnsupportedFormat,
};

struct FloatLiteralError {
  FloatLiteralErrorKind kind;
  // The byte offset of an invalid suffix in the text. Zero for any other error.
  std::size_t offset = 0;
};

// Parse a preprocessing number as a floating constant (C23 6.4.4.2). The size of the type selected by the suffix
// chooses binary32 or binary64 rounding. Digit separators need C23.
std::expected<FloatLiteral, FloatLiteralError> parse_float_literal(std::string_view text, const DataLayout &layout,
                                                                   const CompileOptions &options);

} // namespace pepp::tc::c
