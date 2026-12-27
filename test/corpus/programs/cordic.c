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

/* Calls the functions of https://github.com/johnhw/cordic at commit b32d0fae7bbf, under the MIT license in
   data/about/dep/cordic.txt. cordic/cordic-16.h is the unmodified original. */

// Computes sines and cosines in 16-bit and 32-bit fixed point, with signed right shifts by a variable count.

// No standard type has exactly 32 bits on both Pep/10 and an LP64 host.
typedef _BitInt(32) int32_t;

#include "cordic/cordic-16.h"
#include "cordic/cordic-32.h"

static unsigned short checksum;

static void record(unsigned short value) { checksum = (unsigned short)(checksum * 31 + value); }

static void record_32(int32_t value) {
  record((unsigned short)(value >> 16));
  record((unsigned short)value);
}

int main(void) {
  int i;
  // The angles run from -pi/2 to pi/2 in steps of pi/32.
  for (i = -16; i <= 16; i++) {
    int s, c;
    int32_t s_32, c_32;
    cordic(i * (half_pi / 16), &s, &c, CORDIC_NTAB);
    record((unsigned short)s);
    record((unsigned short)c);
    cordic_32(i * (half_pi_32 / 16), &s_32, &c_32, CORDIC_NTAB_32);
    record_32(s_32);
    record_32(c_32);
  }
  return checksum & 0x7FFF;
}
