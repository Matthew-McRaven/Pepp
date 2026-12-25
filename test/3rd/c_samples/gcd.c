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

static long gcd32(long a, long b) {
  if (a < 0L) a = -a;
  if (b < 0L) b = -b;
  while (b != 0L) {
    long t = a % b;
    a = b;
    b = t;
  }
  return a;
}

static void show(long a, long b) {
  print_str("gcd32(");
  print_long(a);
  print_str(", ");
  print_long(b);
  print_str(")=");
  print_long(gcd32(a, b));
  putchar('\n');
}

int main(void) {
  show(1071000L, 462000L);
  show(-48L, 18L);
  show(17L, 0L);
  show(0L, 0L);
  show(2147483647L, 65536L);
  show(123456789L, 987654321L);
  return 0;
}
