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
// Signed and unsigned multiplication agree in the low 64 bits of the product.
long long __muldi3(long long a, long long b) {
  unsigned long long multiplicand = (unsigned long long)a, multiplier = (unsigned long long)b, product = 0;
  // The loop runs once per bit up to the multiplier's highest set bit, so multiply by the smaller operand. A negative
  // operand has its highest bit set, and would take every iteration.
  if (multiplier > multiplicand) {
    unsigned long long larger = multiplier;
    multiplier = multiplicand;
    multiplicand = larger;
  }
  while (multiplier) {
    if (multiplier & 1) product += multiplicand;
    multiplicand <<= 1;
    multiplier >>= 1;
  }
  return (long long)product;
}
