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

// The quotient truncates toward zero.
long long __divdi3(long long a, long long b) {
  const unsigned long long magnitude_a = a < 0 ? 0ull - (unsigned long long)a : (unsigned long long)a;
  const unsigned long long magnitude_b = b < 0 ? 0ull - (unsigned long long)b : (unsigned long long)b;
  const unsigned long long quotient = __udivmoddi4(magnitude_a, magnitude_b, 0);
  return (a < 0) != (b < 0) ? (long long)(0ull - quotient) : (long long)quotient;
}
