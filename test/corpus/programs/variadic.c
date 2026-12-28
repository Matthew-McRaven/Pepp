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
// Formats numbers, strings and records through a va_list, and folds the characters into a checksum.
#include <stdarg.h>

struct point {
  char x, y;
  int weight;
};

static char line[64];
static int length;

static void append(char c) { line[length++] = c; }

static void append_number(unsigned long value, unsigned base) {
  char digits[11];
  int count = 0;
  do digits[count++] = "0123456789abcdef"[value % base];
  while (value /= base);
  while (count > 0) append(digits[--count]);
}

static void append_signed(long value) {
  if (value < 0) append('-');
  append_number(value < 0 ? -(unsigned long)value : (unsigned long)value, 10);
}

// The caller may only pass its list to va_end after the call (C23 7.16p4).
static void append_all(const char *format, va_list arguments) {
  for (; *format; ++format) switch (*format) {
    case 'c': append((char)va_arg(arguments, int)); break;
    case 'd': append_signed(va_arg(arguments, int)); break;
    case 'l': append_signed(va_arg(arguments, long)); break;
    case 'x': append_number(va_arg(arguments, unsigned long long) >> 20, 16); break;
    case 's':
      for (const char *text = va_arg(arguments, const char *); *text; ++text) append(*text);
      break;
    case 'p': {
      const struct point point = va_arg(arguments, struct point);
      append_signed(point.x * point.weight + point.y);
      break;
    }
    default: append(*format);
    }
}

static int format_line(const char *format, ...) {
  va_list arguments;
  length = 0;
  va_start(arguments, format);
  append_all(format, arguments);
  va_end(arguments);
  return length;
}

// Reads the list twice, once to find the largest argument and once to sum the differences from it.
static long spread(int count, ...) {
  va_list first, second;
  long largest = 0, sum = 0;
  va_start(first, count);
  va_copy(second, first);
  for (int i = 0; i < count; ++i) {
    const long value = va_arg(first, long);
    if (value > largest) largest = value;
  }
  va_end(first);
  for (int i = 0; i < count; ++i) sum += largest - va_arg(second, long);
  va_end(second);
  return sum;
}

int main(void) {
  unsigned sum = 0;
  for (int step = 1; step <= 5; ++step) {
    const struct point point = {(char)step, 'a', -100 * step};
    const char narrow = (char)('A' + step);
    const int count = format_line("c=d,l;x s p", narrow, -6553 * step, 70000L * step, 0x123456789ABULL * (unsigned)step,
                                  &"text"[step % 4], point);
    for (int i = 0; i < count; ++i) sum = (sum * 31 + (unsigned char)line[i]) & 0xFFFF;
    sum = (sum + (unsigned)(spread(step, 100000L, -5L, 300L * step, 7L, 65536L) % 10007)) & 0xFFFF;
  }
  return (int)(sum % 10007);
}
