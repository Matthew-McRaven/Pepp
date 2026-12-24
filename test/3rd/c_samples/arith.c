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

// Volatile operands stop the compiler from folding the operations.
static volatile int a = 1234, b = 7, neg = -1234;
static volatile unsigned ua = 50000u, ub = 7u;
static volatile long la = 1234567L, lb = 891L, lneg = -1234567L;
static volatile unsigned long ula = 3000000000UL, ulb = 12345UL;
static volatile int shift = 3;

static void line(const char *name, long value) {
  print_str(name);
  putchar('=');
  print_long(value);
  putchar('\n');
}

static void uline(const char *name, unsigned long value) {
  print_str(name);
  putchar('=');
  print_ulong(value);
  putchar('\n');
}

int main(void) {
  line("mul", a * b);
  line("div", a / b);
  line("rem", a % b);
  line("negdiv", neg / b);
  line("negrem", neg % b);
  line("shl", a << shift);
  line("sar", neg >> shift);
  uline("udiv", ua / ub);
  uline("urem", ua % ub);
  uline("ushr", ua >> shift);
  uline("ult", ua < ub);
  uline("ugt", ua > ub);
  line("lmul", la * lb);
  line("ldiv", la / lb);
  line("lrem", la % lb);
  line("lnegdiv", lneg / lb);
  line("lnegrem", lneg % lb);
  line("ladd", la + lb);
  line("lsub", lb - la);
  line("lshl", la << shift);
  line("lsar", lneg >> shift);
  line("lslt", lneg < lb);
  uline("ludiv", ula / ulb);
  uline("lurem", ula % ulb);
  uline("lushr", ula >> shift);
  uline("lult", ula < ulb);
  uline("lugt", ula > ulb);
  return 0;
}
