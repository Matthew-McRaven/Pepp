/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This file is part of Pepp.
 *
 * Pepp is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 3, or (at your option) any later
 * version.
 *
 * Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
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

// Signed and unsigned multiplication agree in the low 32 bits of the product.
long __mulsi3(long a, long b) {
  unsigned long multiplicand = (unsigned long)a, multiplier = (unsigned long)b, product = 0;
  // The loop runs once per bit up to the multiplier's highest set bit, so multiply by the smaller operand. A negative
  // operand has its highest bit set, and would take every iteration.
  if (multiplier > multiplicand) {
    unsigned long larger = multiplier;
    multiplier = multiplicand;
    multiplicand = larger;
  }
  // The smaller operand is negative only if both are, and negating both keeps the product.
  if ((long)multiplier < 0) {
    multiplier = 0 - multiplier;
    multiplicand = 0 - multiplicand;
  }
  // Split the multiplier into words, since testing and shifting a word costs less than a 32-bit value. The high word
  // changes only the high word of the product, so a 16-bit multiplication is enough.
  unsigned low = (unsigned)multiplier, high = (unsigned)(multiplier >> 16), low_multiplicand = (unsigned)multiplicand;
  while (low) {
    if (low & 1) product += multiplicand;
    multiplicand <<= 1;
    low >>= 1;
  }
  if (high) product += (unsigned long)(unsigned)__mulhi3((int)low_multiplicand, (int)high) << 16;
  return (long)product;
}
