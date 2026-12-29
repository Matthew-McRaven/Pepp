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
// A shift by the width already clears every bit, so clamp the count to bound the loop.
fixint_t __lshrXi3(fixint_t a, int count) {
  fixuint_t value = (fixuint_t)a;
  if (count > 8 * (int)sizeof(a)) count = 8 * (int)sizeof(a);
  while (count > 0) {
    value >>= 1;
    --count;
  }
  return (fixint_t)value;
}

#undef fixint_t
#undef fixuint_t
#undef __lshrXi3
