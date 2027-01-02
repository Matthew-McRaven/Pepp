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
fixuint_t __udivmodXi4(fixuint_t num, fixuint_t den, int modwanted) {
  if (!den) return modwanted ? num : 0;
  fixuint_t quotient = 0;
  int shift = 0;
  // Shift the divisor left until it lines up under the dividend's leading bit.
  while (den < num && (fixint_t)den >= 0) {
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

#undef fixint_t
#undef fixuint_t
#undef __udivmodXi4
