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

#include <stdarg.h>
#include <stdlib.h>

// The low word of HIGH is 0, so a condition reading that word alone is false.
#define HIGH 0x100000000LL
#define BOTH 0x500000003LL

static void check(int condition) {
  if (!condition) abort();
}

static int has_words(long long value, int high, int low) { return (int)(value >> 32) == high && (int)value == low; }

static int find_case(long long value) {
  switch (value) {
  case 0: return 1;
  case 2: return 2;
  case 3: return 3;
  case HIGH: return 4;
  default: return 5;
  }
}

static int find_constant_case(void) {
  switch (BOTH) {
  case 3: return 1;
  case BOTH: return 0;
  default: return 2;
  }
}

static long long choose(int condition) { return condition ? HIGH : BOTH; }

static int check_variadic(int count, ...) {
  va_list args;
  va_start(args, count);
  const long long first = va_arg(args, long long);
  const int second = va_arg(args, int);
  const long long third = va_arg(args, long long);
  va_end(args);
  return has_words(first, 5, 3) && second == 9 && has_words(third, -1, 0);
}

static void check_conditions(void) {
  int count = 0;
  if (HIGH) ++count;
  if (0LL) count = 100;
  if (!HIGH) count = 100;
  if (HIGH && BOTH) ++count;
  if (0 || HIGH) ++count;
  count += HIGH ? 1 : 100;
  while (HIGH)
    if (++count == 5) break;
  do
    if (++count == 7) break;
  while (HIGH);
  for (; HIGH;)
    if (++count == 8) break;
  check(count == 8);
}

// Value numbering must keep the variables apart, since their widths differ.
static int combine_widths(int condition) {
  long long wide = 65;
  int narrow = 65;
  if (condition) {
    wide = 66;
    narrow = 66;
  }
  return (unsigned short)wide & narrow;
}

int main(void) {
  static long long object = BOTH;
  static int target;
  static volatile int zero;
  check_conditions();
  check(has_words(object, 5, 3));
  object = HIGH;
  check(has_words(object, 1, 0));
  // The words of HIGH + 2 OR to 3, which is another case value.
  check(find_case(HIGH + 2) == 5 && find_case(HIGH) == 4 && find_case(3) == 3 && find_constant_case() == 0);
  check(has_words(choose(1), 1, 0) && has_words(choose(0), 5, 3));
  check(check_variadic(3, BOTH, 9, -HIGH));
  check(HIGH != 0 && HIGH != 2 * HIGH && HIGH + 1 > HIGH && 1 < HIGH && -HIGH < 0);
  check(1LL << 32 == HIGH && HIGH >> 32 == 1 && 1 << 5LL == 32 && (int)HIGH == 0 && (_Bool)HIGH);
  check(combine_widths(zero) == 65 && combine_widths(!zero) == 66);
  // Converting an address to unsigned long long zero-extends it.
  const unsigned long long address = (unsigned long long)&target;
  check(address >> 32 == 0 && (int *)(unsigned)address == &target);
  return 0;
}
