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

/* Calls functions of https://github.com/PetteriAimonen/libfixmath at commit 27afec42fc5c, under the MIT license in
   data/about/dep/libfixmath.txt. */

// Computes with 16.16 fixed point, with 32-bit divisions, 64-bit products and signed 64-bit shifts by a variable.

// No standard type has exactly 32 bits on both Pep/10 and an LP64 host.
typedef _BitInt(32) int32_t;
typedef unsigned _BitInt(32) uint32_t;
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef long long int64_t;

#include "libfixmath/fix16.c"

static unsigned short checksum;

static void record(uint32_t value) {
  checksum = (unsigned short)(checksum * 31 + (unsigned short)(value >> 16));
  checksum = (unsigned short)(checksum * 31 + (unsigned short)value);
}

static const fix16_t values[] = {0, 1, -1, 1144, 0x10000, -0x18000, 205887, -0x123456, 0x7FFFFFFF, -0x7FFFFFFF - 1};
static const uint8_t fractions[] = {0, 1, 100, 255};

int main(void) {
  int i, j, k;
  for (i = 0; i < sizeof values / sizeof values[0]; i++)
    for (j = 0; j < sizeof values / sizeof values[0]; j++) {
      record(fix16_mul(values[i], values[j]));
      record(fix16_div(values[i], values[j]));
      if (values[j] != 0) record(fix16_mod(values[i], values[j]));
    }
  for (i = 1; i < sizeof values / sizeof values[0]; i++)
    for (k = 0; k < sizeof fractions; k++) {
      record(fix16_lerp8(values[i - 1], values[i], fractions[k]));
      // Multiplying by 257 scales 255 to 65535.
      record(fix16_lerp16(values[i - 1], values[i], (uint16_t)(fractions[k] * 257u)));
    }
  return checksum & 0x7FFF;
}
