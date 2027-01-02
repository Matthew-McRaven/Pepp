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
#include "pep10_io.h"

static void pr(long long v) {
  print_long((long)(v >> 32));
  putchar(' ');
  print_ulong((unsigned long)(v & 0xFFFFFFFFLL));
  putchar('\n');
}

static volatile long long a = 123456789012LL, b = 1000003LL, n = -987654321098LL;
static volatile int k = 5;

int main(void) {
  pr(a * b);
  pr(a / b);
  pr(a % b);
  pr(n / b);
  pr(n % b);
  pr(n * b);
  pr(a << k);
  pr(n >> k);
  pr((long long)((unsigned long long)n >> k));
  pr(a / 7);
  return 0;
}
