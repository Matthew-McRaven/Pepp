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

// Like __udivmodsi4, but for a nonzero divisor of one word. Uses short division on 16-bit digits, since 16-bit shifts
// and comparisons cost less than 32-bit ones.
static unsigned long divide_by_word(unsigned long num, unsigned den, int modwanted) {
  const unsigned high = (unsigned)(num >> 16);
  unsigned low = (unsigned)num, remainder = high, quotient_high = 0;
  if (!high) return __udivmodhi4(low, den, modwanted);
  if (high >= den) {
    remainder = __udivmodhi4(high, den, 1);
    if (!modwanted) quotient_high = __udivmodhi4(high, den, 0);
  }
  // Move each bit of the low word into the remainder, and shift a bit of the quotient into its place.
  for (int i = 16; i; --i) {
    const int carry = (int)remainder < 0;
    remainder <<= 1;
    if ((int)low < 0) ++remainder;
    low <<= 1;
    if (carry || remainder >= den) {
      remainder -= den;
      ++low;
    }
  }
  return modwanted ? remainder : (unsigned long)quotient_high << 16 | low;
}

// Division by zero returns a quotient of 0 and the dividend as the remainder.
unsigned long __udivmodsi4(unsigned long num, unsigned long den, int modwanted) {
  if (!den) return modwanted ? num : 0;
  else if (den < 65536) return divide_by_word(num, (unsigned)den, modwanted);
  unsigned long quotient = 0;
  int shift = 0;
  // Shift the divisor left until it lines up under the dividend's leading bit.
  while (den < num && (long)den >= 0) {
    den <<= 1;
    ++shift;
  }
  // Subtract the divisor at each position, from the leading bit down.
  do {
    quotient <<= 1;
    if (num >= den) {
      num -= den;
      ++quotient;
    }
    den >>= 1;
  } while (shift--);
  return modwanted ? num : quotient;
}
