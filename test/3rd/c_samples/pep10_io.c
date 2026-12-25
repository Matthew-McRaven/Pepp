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

// The memory-mapped output port, which the OS exports.
extern volatile unsigned char charOut;

int putchar(int c) {
  charOut = (unsigned char)c;
  return c;
}

void print_str(const char *s) {
  while (*s) putchar(*s++);
}

int puts(const char *s) {
  print_str(s);
  putchar('\n');
  return 0;
}

void print_ulong(unsigned long u) {
  char digits[10];
  int count = 0;
  do {
    digits[count++] = (char)('0' + (int)(u % 10UL));
    u /= 10UL;
  } while (u);
  while (count) putchar(digits[--count]);
}

void print_long(long n) {
  if (n < 0L) {
    putchar('-');
    print_ulong(0UL - (unsigned long)n);
  } else print_ulong((unsigned long)n);
}

void print_int(int n) { print_long((long)n); }
