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

// Keeps more values live at once than there are registers.
static int spill(const int *p) {
  int v0 = p[0], v1 = p[1], v2 = p[2], v3 = p[3], v4 = p[4], v5 = p[5], v6 = p[6], v7 = p[7], v8 = p[8], v9 = p[9];
  int w0 = p[10], w1 = p[11], w2 = p[12], w3 = p[13], w4 = p[14], w5 = p[15], w6 = p[16], w7 = p[17], w8 = p[18];
  int x0 = p[19], x1 = p[20], x2 = p[21], x3 = p[22], x4 = p[23], x5 = p[24], x6 = p[25], x7 = p[26], x8 = p[27];
  int sum = 0;
  for (int i = 0; i < 3; ++i) {
    sum += fibonacci(v0 + i) + v1 * 2 - v2 + v3 - v4 + v5 - v6 + v7 - v8 + v9 - w0 + w1 - w2 + w3 - w4 + w5 - w6 + w7;
    sum += w8 - x0 + x1 - x2 + x3 - x4 + x5 - x6 + x7 - x8;
    v1 = v2, v2 = v1 + i;
  }
  return sum;
}

// Rotates 26 values and swaps two more on each iteration. The two have the fewest uses, so they get no register.
static int rotate(const int *p, int count) {
  int v0 = p[0], v1 = p[1], v2 = p[2], v3 = p[3], v4 = p[4], v5 = p[5], v6 = p[6], v7 = p[7], v8 = p[8], v9 = p[9];
  int w0 = p[10], w1 = p[11], w2 = p[12], w3 = p[13], w4 = p[14], w5 = p[15], w6 = p[16], w7 = p[17], w8 = p[18];
  int x0 = p[19], x1 = p[20], x2 = p[21], x3 = p[22], x4 = p[23], x5 = p[24], x6 = p[25], y0 = p[26], y1 = p[27];
  for (int i = 0; i < count; ++i) {
    const int v = v0, y = y0;
    v0 = v1, v1 = v2, v2 = v3, v3 = v4, v4 = v5, v5 = v6, v6 = v7, v7 = v8, v8 = v9, v9 = w0, w0 = w1, w1 = w2;
    w2 = w3, w3 = w4, w4 = w5, w5 = w6, w6 = w7, w7 = w8, w8 = x0, x0 = x1, x1 = x2, x2 = x3, x3 = x4, x4 = x5;
    x5 = x6, x6 = v, y0 = y1, y1 = y;
  }
  int sum = v0 * v0 - v1 * v1 + v2 * v2 - v3 * v3 + v4 * v4 - v5 * v5 + v6 * v6 - v7 * v7 + v8 * v8 - v9 * v9;
  sum += w0 * w0 - w1 * w1 + w2 * w2 - w3 * w3 + w4 * w4 - w5 * w5 + w6 * w6 - w7 * w7 + w8 * w8;
  return sum - x0 * x0 + x1 * x1 - x2 * x2 + x3 * x3 - x4 * x4 + x5 * x5 - x6 * x6 + 3 * y0 - y1;
}

// Needs a jump table, whose holes and bounds select the default case.
static int select(int n) {
  switch (n) {
  case -3: return 1;
  case -2: return 2;
  case 0: return 3;
  case 1: return 4;
  case 3: return 5;
  default: return 0;
  }
}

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

  for (int i = 0; i < 10; ++i) check(select(i - 5) == "0012034050"[i] - '0');
  check(spill(values) == -200);
  check(rotate(values, 3) == 212436 && rotate(values, 4) == -209626);
  check(alternate(1, 2, 3, 4, 5, 6, 7, 8, 9, 100) == -95);
  check(fibonacci(15) == 610);
  int (*volatile function)(int) = fibonacci;
  check(function(10) == 55);
  exit(calls == 1 + sizeof expected + 18 ? 0 : 2);
}
