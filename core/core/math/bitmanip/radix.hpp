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

#include "core/integers.h"

namespace bits {
// The base in which an integer is written.
enum class Radix : u8 { Binary, Octal, Decimal, Hexadecimal };

// The syntax of numeric escape sequences in a string (e.g., \x41).
enum class NumericEscapes : u8 {
  // \xHH takes exactly two digits. \0 is the only octal escape, even before a digit.
  TwoHexDigits,
  // As in GNU as, \x keeps the low byte of all following hex digits, and an octal escape has 1 to 3 digits.
  Gas,
};

// Returns the numeric base of radix (e.g., 16 for Hexadecimal).
constexpr int base_of(Radix radix) noexcept {
  switch (radix) {
  case Radix::Binary: return 2;
  case Radix::Octal: return 8;
  case Radix::Decimal: return 10;
  case Radix::Hexadecimal: return 16;
  }
  return 10;
}
} // namespace bits
