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

static void check(int condition) {
  if (!condition) abort();
}

// The optimizer cannot fold an operation on a volatile operand.
static volatile unsigned _BitInt(7) u7 = 100;
static volatile _BitInt(7) s7 = -20, least = -64;
static volatile unsigned _BitInt(33) u33 = 0x1FFFFFFFFuwb;
static volatile _BitInt(40) s40 = -0x7000000000wb;
static volatile int wide = 300;

struct fields {
  _BitInt(9) a : 5;
  unsigned _BitInt(40) b : 35;
  _BitInt(23) c;
};

// An unsigned result wraps at the width of its type (C23 6.2.5p11).
static void check_unsigned(void) {
  check(u7 + u7 == 72 && u7 * u7 == 16 && u7 - u7 - u7 == 28);
  check(u7 << 1 == 72 && u7 >> 3 == 12 && u7 / 3uwb == 33);
  check(-u7 == 28 && ~u7 == 27);
  check(u33 + 1 == 0 && u33 << 32 == 0x100000000 && ~u33 == 0);
}

// Signed overflow is undefined (C23 6.5p5), and we wrap it.
static void check_signed(void) {
  check(s7 + s7 == -40 && s7 * 3wb == -60 && s7 - s7 - s7 == 20);
  check(-s7 == 20 && ~s7 == 19 && -s7 << 1 == 40);
  check(s7 / 3wb == -6 && s7 % 3wb == -2 && s7 >> 2 == -5);
  check(least / -1wb == -64 && least % -1wb == 0 && -least == -64 && least - 1wb == 63);
  check(s40 + s40 / 8 == -0x7E00000000 && s40 * 1wb < s7);
}

// Narrowing to a signed type wraps, an implementation-defined result (C23 6.3.1.3p3).
static void check_conversions(void) {
  check((unsigned _BitInt(7))wide == 44 && (_BitInt(7))(wide / 3) == -28 && (_BitInt(9))wide == -212);
  check((int)s7 == -20 && (long long)s7 == -20 && (unsigned char)s7 == 236 && (_BitInt(40))s7 == -20);
  check((long long)s40 == -0x7000000000 && (int)(s40 >> 32) == -0x70 && (unsigned _BitInt(39))s40 == 0x1000000000);
  check((_Bool)u7 && (_BitInt(7))u7 == -28);
}

static void check_objects(void) {
  struct fields fields = {.a = (_BitInt(9))-9, .b = 0x7FFFFFFFFuwb, .c = (_BitInt(23))-1000000};
  fields.a += 1wb;
  fields.b += 1;
  ++fields.c;
  check(fields.a == -8 && fields.b == 0 && fields.c == -999999);
  u7 = 127;
  check(u7++ == 127 && u7 == 0 && --u7 == 127);
}

static int find_case(_BitInt(7) value) {
  switch (value) {
  case -20: return 1;
  case 20: return 2;
  default: return 3;
  }
}

static unsigned _BitInt(11) sum(int count, ...) {
  va_list args;
  va_start(args, count);
  unsigned _BitInt(11) ret = va_arg(args, _BitInt(8)) == -5;
  ret += va_arg(args, unsigned _BitInt(13));
  ret += va_arg(args, _BitInt(40)) == -3;
  va_end(args);
  return ret;
}

int main(void) {
  check_unsigned();
  check_signed();
  check_conversions();
  check_objects();
  check(find_case(s7) == 1 && find_case(-s7) == 2 && find_case(0) == 3);
  check(sum(3, (_BitInt(8))-5, 8191uwb, (_BitInt(40))-3) == 1);
  return 0;
}
