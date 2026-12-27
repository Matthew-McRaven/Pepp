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
// Wraps unsigned 16-bit products, and widens signed 16-bit values to 64 bits. A _BitInt is not promoted to int.
int main(void) {
  const unsigned _BitInt(16) multiplier = 25173;
  const unsigned _BitInt(16) increment = 13849;
  unsigned _BitInt(16) x = 1;
  _BitInt(64) sum = 0;
  for (int i = 0; i < 100; ++i) {
    x = x * multiplier + increment;
    const _BitInt(64) wide = (_BitInt(16))x;
    sum += wide * wide;
  }
  unsigned _BitInt(64) bits = (unsigned _BitInt(64))sum;
  unsigned _BitInt(16) checksum = 0;
  for (int i = 0; i < 4; ++i) {
    checksum ^= (unsigned _BitInt(16))bits;
    bits >>= 16;
  }
  return (int)(checksum & 0x7FFF);
}
