/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This file is part of Pepp.
 *
 * Pepp is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 3, or (at your option) any later
 * version.
 *
 * Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * Under Section 7 of GPL version 3, you are granted additional
 * permissions described in the GCC Runtime Library Exception, version
 * 3.1, as published by the Free Software Foundation.
 *
 * You should have received a copy of the GNU General Public License and
 * a copy of the GCC Runtime Library Exception along with this program;
 * see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
 * <https://www.gnu.org/licenses/>.
 */
#include "local-stdio.h"

typedef __UINTPTR_TYPE__ uintptr_t;

_Noreturn void abort(void);

enum length { LENGTH_INT, LENGTH_CHAR, LENGTH_LONG };

// The put functions return the number of characters written.
static int put_string(FILE *stream, const char *s) {
  int count = 0;
  for (; s[count] != '\0'; ++count) stream->put(s[count], stream);
  return count;
}

// Writes the prefix only before a nonzero value. Callers must pass 8, 10 or 16 as the base.
static int put_unsigned(FILE *stream, unsigned long value, unsigned base, const char *prefix) {
  // Base 8 needs the most digits, one for each 3 bits.
  char digits[8 * sizeof value / 3 + 2];
  char *first = digits + sizeof digits - 1;
  const int prefix_length = value != 0 ? put_string(stream, prefix) : 0;
  *first = '\0';
  do {
    *--first = "0123456789abcdef"[value % base];
    value /= base;
  } while (value != 0);
  return prefix_length + put_string(stream, first);
}

static int put_signed(FILE *stream, long value) {
  if (value >= 0) return put_unsigned(stream, (unsigned long)value, 10, "");
  stream->put('-', stream);
  return 1 + put_unsigned(stream, -(unsigned long)value, 10, "");
}

static long signed_argument(__builtin_va_list *arg, enum length length) {
  if (length == LENGTH_LONG) return __builtin_va_arg(*arg, long);
  const int value = __builtin_va_arg(*arg, int);
  return length == LENGTH_CHAR ? (signed char)value : value;
}

static unsigned long unsigned_argument(__builtin_va_list *arg, enum length length) {
  if (length == LENGTH_LONG) return __builtin_va_arg(*arg, unsigned long);
  const unsigned value = __builtin_va_arg(*arg, unsigned);
  return length == LENGTH_CHAR ? (unsigned char)value : value;
}

// Consumes a length modifier, and returns LENGTH_INT if there is none.
static enum length read_length_modifier(const char *restrict *format) {
  if ((*format)[0] == 'h' && (*format)[1] == 'h') {
    *format += 2;
    return LENGTH_CHAR;
  } else if (**format == 'l') {
    ++*format;
    return LENGTH_LONG;
  }
  return LENGTH_INT;
}

// Accepts %[#][hh|l][diuox], %c, %s and %p, and aborts for any other conversion specification (C23 7.23.6.1).
int vfprintf(FILE *restrict stream, const char *restrict format, __builtin_va_list arg) {
  int count = 0;
  for (; *format != '\0'; ++format) {
    if (*format != '%') {
      stream->put(*format, stream);
      ++count;
      continue;
    }

    const char *const start = ++format;
    const bool is_alternative_form = *format == '#';
    if (is_alternative_form) ++format;
    const enum length length = read_length_modifier(&format);
    const char conversion = *format;
    if (conversion == 'd' || conversion == 'i') count += put_signed(stream, signed_argument(&arg, length));
    else if (conversion == 'u') count += put_unsigned(stream, unsigned_argument(&arg, length), 10, "");
    else if (conversion == 'o')
      count += put_unsigned(stream, unsigned_argument(&arg, length), 8, is_alternative_form ? "0" : "");
    else if (conversion == 'x')
      count += put_unsigned(stream, unsigned_argument(&arg, length), 16, is_alternative_form ? "0x" : "");
    // %c, %s and %p accept neither the flag nor a length modifier.
    else if (format != start) abort();
    else if (conversion == 's') count += put_string(stream, __builtin_va_arg(arg, const char *));
    else if (conversion == 'p') count += put_unsigned(stream, (uintptr_t)__builtin_va_arg(arg, void *), 16, "0x");
    else if (conversion == 'c') {
      stream->put((char)__builtin_va_arg(arg, int), stream);
      ++count;
    } else abort();
  }
  return count;
}
