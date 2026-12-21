/*
 * Copyright (C) 2000-2026 Free Software Foundation, Inc.
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This file is derived from libgcc/udivmodsi4.c, which is part of GCC.
 *
 * This file is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 3, or (at your option) any later
 * version.
 *
 * This file is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * Under Section 7 of GPL version 3, you are granted additional
 * permissions described in the GCC Runtime Library Exception, version
 * 3.1, as published by the Free Software Foundation.
 *
 * You should have received a copy of the GNU General Public License and
 * a copy of the GCC Runtime Library Exception along with this program;
 * see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
 * <https://www.gnu.org/licenses/>.
 */
#include "int_lib.h"

// Division by zero returns a quotient of 0 and the dividend as the remainder.
unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, int modwanted) {
  unsigned long long bit = 1, quotient = 0;
  // Shift the divisor left until it lines up under the dividend's leading bit.
  while (den < num && bit && !(den & 0x8000000000000000ull)) {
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
