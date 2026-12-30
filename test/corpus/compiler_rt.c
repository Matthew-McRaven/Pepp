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

// Compares compiler-rt's C versions with its Pep/10 assembly, or on RV32 with tacemu's operators. main returns 0 if all
// results match, and otherwise 1000 times the number of the first failing check plus the index of its first failing pair
// of operands, both counted from 1. See `python3 test/corpus mutate --help`.

// Rename the C versions, since a C definition under the original name replaces the assembly.
#define __divhi3 c_divhi3
#define __modhi3 c_modhi3
#define __udivhi3 c_udivhi3
#define __umodhi3 c_umodhi3
#define __udivmodhi4 c_udivmodhi4
#define __mulhi3 c_mulhi3
#define __mulsi3 c_mulsi3
#define __udivmodsi4 c_udivmodsi4
#define __divsi3 c_divsi3
#define __modsi3 c_modsi3
#define __udivsi3 c_udivsi3
#define __umodsi3 c_umodsi3
#define __ashlsi3 c_ashlsi3
#define __ashrsi3 c_ashrsi3
#define __muldi3 c_muldi3

#include "../../core/crt/compiler-rt/ashlsi3.c"
#include "../../core/crt/compiler-rt/ashrsi3.c"
#include "../../core/crt/compiler-rt/divhi3.c"
#include "../../core/crt/compiler-rt/divsi3.c"
#include "../../core/crt/compiler-rt/modhi3.c"
#include "../../core/crt/compiler-rt/modsi3.c"
#include "../../core/crt/compiler-rt/muldi3.c"
#include "../../core/crt/compiler-rt/mulhi3.c"
#include "../../core/crt/compiler-rt/mulsi3.c"
#include "../../core/crt/compiler-rt/udivhi3.c"
#include "../../core/crt/compiler-rt/udivmodhi4.c"
#include "../../core/crt/compiler-rt/udivmodsi4.c"
#include "../../core/crt/compiler-rt/udivsi3.c"
#include "../../core/crt/compiler-rt/umodhi3.c"
#include "../../core/crt/compiler-rt/umodsi3.c"

#undef __divhi3
#undef __modhi3
#undef __udivhi3
#undef __umodhi3
#undef __udivmodhi4
#undef __mulhi3
#undef __mulsi3
#undef __udivmodsi4
#undef __divsi3
#undef __modsi3
#undef __udivsi3
#undef __umodsi3
#undef __ashlsi3
#undef __ashrsi3
#undef __muldi3

#ifdef __riscv
// tacemu stops at a division by zero or a shift count out of range.
#define FIRST_DIVISOR 1
#define FIRST_COUNT 0
#define LAST_COUNT 31
#else
#define FIRST_DIVISOR 0
#define FIRST_COUNT -1
#define LAST_COUNT 34
#endif

const unsigned values[] = {0,      1,      2,      7,      10,     255,    256,    1000,
                           0x3FFF, 0x4000, 0x4001, 0x7FFF, 0x8000, 0x8001, 0xC003, 0xFFFF};
const unsigned long long_values[] = {0,       7,         1000,       0x4000,     0x4001,     0xC003,
                                     0x10003, 0x2345678, 0x7ABC1234, 0x80000000, 0xFFFF0000, 0xFFFFFFF9};
const long shift_values[] = {0x12345678, 0x89ABCDEF, 0x80000000, 0x00FF80FF, -1};
const unsigned long long long_long_values[] = {0,
                                               3,
                                               0xFFFF,
                                               0x10000,
                                               0xFFFFFFFF,
                                               0x500000007,
                                               0x123456789ABCDEF0,
                                               0x8000000000000000,
                                               0xFEDCBA9876543211,
                                               0xFFFF0000FFFF0001,
                                               0xFFFFFFFFFFFFFFFF};
// Returns the one-based index of the first pair whose two results differ, or 0.
int check(void) {
  const int count = sizeof values / sizeof *values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = FIRST_DIVISOR; j < count; ++j) {
      const unsigned a = values[i], b = values[j];
      ++index;
      if (a / b != c_udivhi3(a, b) || a % b != c_umodhi3(a, b)) return index;
      if ((int)a / (int)b != c_divhi3(a, b) || (int)a % (int)b != c_modhi3(a, b)) return index;
      // The outer loop counter reaches every entry of the jump table in mulhi3.pep.
      if (a * b != c_mulhi3(a, b) || i * b != c_mulhi3(i, b)) return index;
      const unsigned long high_a = (unsigned long)a << 16 | b, high_b = (unsigned long)b << 16 | a;
      if (high_a * high_b != c_mulsi3(high_a, high_b) || (unsigned long)a * b != c_mulsi3(a, b)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of long values whose two results differ, or 0.
int check_long(void) {
  const int count = sizeof long_values / sizeof *long_values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = FIRST_DIVISOR; j < count; ++j) {
      const unsigned long a = long_values[i], b = long_values[j];
      ++index;
      if (a / b != c_udivsi3(a, b) || a % b != c_umodsi3(a, b)) return index;
      if ((long)a / (long)b != c_divsi3(a, b) || (long)a % (long)b != c_modsi3(a, b)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of value and count whose two results differ, or 0.
int check_shift(void) {
  int index = 0;
  for (int i = 0; i < sizeof shift_values / sizeof *shift_values; ++i)
    for (int count = FIRST_COUNT; count <= LAST_COUNT; ++count) {
      const long a = shift_values[i];
      ++index;
      if (a << count != c_ashlsi3(a, count) || a >> count != c_ashrsi3(a, count)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of long long values whose two products differ, or 0.
int check_long_long(void) {
  const int count = sizeof long_long_values / sizeof *long_long_values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < count; ++j) {
      const unsigned long long a = long_long_values[i], b = long_long_values[j];
      ++index;
      if (a * b != c_muldi3(a, b)) return index;
    }
  return 0;
}
int main(void) {
  int (*const checks[])(void) = {check, check_long, check_shift, check_long_long};
  for (int i = 0; i < sizeof checks / sizeof *checks; ++i) {
    const int index = checks[i]();
    if (index) return (i + 1) * 1000 + index;
  }
  return 0;
}
