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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
// Gives extended alignments (C23 6.2.8p3) to automatic objects, and returns one bit for each check that holds.
#include <stdarg.h>
#include <stdint.h>

#define IS_ALIGNED(address, alignment) ((uintptr_t)(address) % (alignment) == 0)

struct wide {
  char first;
  alignas(16) int values[2];
};

static struct wide make(int n) {
  struct wide w = {7, {n, n + 1}};
  return w;
}

// The char argument shifts the record on the stack by one byte.
static int change_parameter(char odd, struct wide w, int n) {
  w.values[1] += n;
  return IS_ALIGNED(&w, 16) && w.first == 7 && w.values[1] == n + odd;
}

static int check_arguments(int count, ...) {
  int result = 1;
  va_list list;
  va_start(list, count);
  while (count-- > 0) {
    const int before = va_arg(list, int);
    result &= IS_ALIGNED(va_arg(list, struct wide).values, 16) && before == 9;
  }
  va_end(list);
  return result;
}

// The stack pointer differs at each depth, so no fixed offset aligns the buffer.
static int recurse(int depth) {
  alignas(64) char buffer[5] = {depth, 2, 3, 4, 5};
  if (!IS_ALIGNED(buffer, 64) || buffer[4] != 5) return 0;
  return depth == 0 || (recurse(depth - 1) && buffer[0] == depth);
}

// Each case jumps past the declaration of `inner`.
static int jump_into_block(int n) {
  int outer = n;
  switch (n) {
    alignas(32) int inner;
  case 0: inner = 1; return 0;
  default:
    inner = outer + 1;
    int *address = &inner;
    return IS_ALIGNED(address, 32) && *address == n + 1;
  }
}

int main(void) {
  alignas(32) int scalar = 3;
  int *address = &scalar;
  struct wide local = make(4);
  const bool checks[] = {
      IS_ALIGNED(address, 32) && *address == 3,
      IS_ALIGNED(&local, 16) && local.first == 7 && local.values[1] == 5,
      change_parameter(5, local, 2) && local.values[1] == 5,
      IS_ALIGNED(make(1).values, 16),
      make(6).values[1] == 7,
      check_arguments(2, 9, local, 9, make(3)),
      recurse(3),
      jump_into_block(4),
      IS_ALIGNED((&(struct wide){1, {2, 3}}), 16),
  };
  const int check_count = sizeof checks / sizeof checks[0];
  int result = 0;
  for (int i = 0; i < check_count; ++i) result |= checks[i] << i;
  return result;
}
