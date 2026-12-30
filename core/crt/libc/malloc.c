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

enum { HEAP_SIZE = 1024 };
static_assert(HEAP_SIZE % __BIGGEST_ALIGNMENT__ == 0);
static alignas(__BIGGEST_ALIGNMENT__) unsigned char heap[HEAP_SIZE];
static size_t used;

void *malloc(size_t size) {
  const size_t alignment = __BIGGEST_ALIGNMENT__;
  // A block of size 0 needs an address of its own (C23 7.24.3p1).
  if (size == 0) size = 1;
  if (size > HEAP_SIZE - used) return (void *)0;
  void *const block = heap + used;
  used += (size + alignment - 1) / alignment * alignment;
  return block;
}
