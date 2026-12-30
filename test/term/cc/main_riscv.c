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

#include <stdlib.h>

// Takes its last two arguments on the stack.
static int alternate(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j) {
  return a - b + c - d + e - f + g - h + i - j;
}

static int fibonacci(int n) { return n < 2 ? n : fibonacci(n - 1) + fibonacci(n - 2); }

static const char expected[] = "argument";
static const char escaped[] = "\0001\1A\"\\\v\n\377";
static int calls;

static void check(int condition) {
  ++calls;
  if (!condition) abort();
}

int main(int argc, char **argv) {
  if (argc != 2) return 1;
  check(argv[2] == 0);
  for (int i = 0; i < sizeof expected; ++i) check(argv[1][i] == expected[i]);

  // cc -S must print escapes that a following digit cannot extend.
  check(sizeof escaped == 10 && escaped[1] == '1' && escaped[2] == 1 && escaped[3] == 'A' && escaped[6] == '\v');

  // The last elements lie beyond a 12-bit offset from sp.
  int values[1000];
  for (int i = 0; i < 1000; ++i) values[i] = i * i;
  check(values[999] == 998001 && values[999] / -7 == -142571 && values[999] % 1000 == 1);
  check(4000000000u / 7 == 571428571 && 4000000000u % 7 == 3);

  check(alternate(1, 2, 3, 4, 5, 6, 7, 8, 9, 100) == -95);
  check(fibonacci(15) == 610);
  int (*volatile function)(int) = fibonacci;
  check(function(10) == 55);
  exit(calls == 1 + sizeof expected + 6 ? 0 : 2);
}
