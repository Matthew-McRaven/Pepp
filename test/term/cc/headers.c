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
#include <assert.h>
#include <iso646.h>
#include <limits.h>
#include <stdalign.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>

#if __STDC_VERSION__ >= 202311L
_Static_assert(sizeof(nullptr_t) == sizeof(char *), "nullptr_t");
_Static_assert(__STDC_VERSION_ASSERT_H__ == 202311L && __STDC_VERSION_LIMITS_H__ == 202311L &&
               __STDC_VERSION_STDARG_H__ == 202311L && __STDC_VERSION_STDDEF_H__ == 202311L &&
               __STDC_VERSION_STDINT_H__ == 202311L && __STDC_VERSION_STDIO_H__ == 202311L &&
               __STDC_VERSION_STDLIB_H__ == 202311L && __STDC_VERSION_STRING_H__ == 202311L);
#endif
static_assert(alignof(max_align_t) >= alignof(long long), "max_align_t");

#if __STDC_VERSION__ >= 202311L
int require_positive(int value) {
  if (value > 0) return value;
  unreachable();
}
#endif

struct pair {
  char first[3], second;
};
_Static_assert(offsetof(struct pair, second) == 3, "offsetof");

char letter;
noreturn void halt(void) {
  for (;;) {
  }
}

int next(va_list ap) {
  va_list copy;
  va_copy(copy, ap);
  int first = va_arg(copy, int);
  va_end(copy);
  return first;
}

int main(void) {
  bool declared = __bool_true_false_are_defined == 1;
  size_t size = sizeof letter;
  wchar_t wide = L'a';
  ptrdiff_t difference = &letter - &letter;
  assert(declared);
  if (not declared) halt();
  return NULL == 0 and wide != size and difference == 0;
}
