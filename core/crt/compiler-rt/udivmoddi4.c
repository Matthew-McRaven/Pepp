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
 * along long with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * As a special exception, if you link this library with other files to
 * produce an executable, this library does not by itself cause the
 * resulting executable to be covered by the GNU General Public License.
 * This exception does not invalidate any other reason why the executable
 * file might be covered by the GNU General Public License.
 */
#include "int_lib.h"

// Division by zero returns a quotient of 0 and the dividend as the remainder.
unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, int modwanted) {
  unsigned long long bit = 1, quotient = 0;
  // Shift the divisor left until it lines up under the dividend's leading bit.
  while (den < num && !(den & 0x8000000000000000ull)) {
    den <<= 1;
    bit <<= 1;
  }
  // Subtract the divisor at each position, from the leading bit down.
  while (bit) {
    if (num >= den) {
      num -= den;
      quotient |= bit;
    }
    den >>= 1;
    bit >>= 1;
  }
  return modwanted ? num : quotient;
}
