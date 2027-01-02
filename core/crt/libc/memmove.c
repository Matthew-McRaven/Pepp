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
typedef typeof(sizeof 0) size_t;

void *memmove(void *s1, const void *s2, size_t n) {
  unsigned char *destination = s1;
  const unsigned char *source = s2;
  // Compare integers, since `<=` on pointers into different objects is undefined (C23 6.5.8p6).
  if ((size_t)destination <= (size_t)source) {
    for (size_t i = 0; i < n; ++i) destination[i] = source[i];
  } else {
    // The destination starts after the source, so copy from the end to read overlapping bytes before overwriting them.
    for (size_t i = n; i > 0; --i) destination[i - 1] = source[i - 1];
  }
  return s1;
}
