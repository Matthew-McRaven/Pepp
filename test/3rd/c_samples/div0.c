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

// Dividing by zero is undefined in C. The Pep/10 runtime returns a quotient of 0 and the dividend as the remainder.
static volatile unsigned a = 1234u, zero = 0u;
static volatile unsigned long b = 123456UL, zero_long = 0UL;
static volatile unsigned long long c = 9876543210ULL, zero_long_long = 0ULL;

static void show(unsigned long quotient, unsigned long remainder) {
  print_ulong(quotient);
  putchar(' ');
  print_ulong(remainder);
  putchar('\n');
}

int main(void) {
  show(a / zero, a % zero);
  show(b / zero_long, b % zero_long);
  show((unsigned long)(c / zero_long_long), (unsigned long)(c % zero_long_long));
  return 0;
}
