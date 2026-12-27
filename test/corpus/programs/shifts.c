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
// Shifts 16-bit, 32-bit and 64-bit integers by a varying count, with left, unsigned right and signed right shifts.
static const unsigned _BitInt(16) shorts[] = {0x1234, 0x89AB};
static const unsigned _BitInt(32) longs[] = {0x12345678, 0x89ABCDEF};
static const unsigned _BitInt(64) long_longs[] = {0x123456789ABCDEF0, 0xFEDCBA9876543211};

static unsigned short checksum;

static void record(unsigned long long value) {
  checksum = (unsigned short)(checksum * 3u ^ value ^ value >> 16 ^ value >> 32 ^ value >> 48);
}

int main(void) {
  // The three tables have equal lengths.
  const int value_count = sizeof shorts / sizeof shorts[0];
  for (int i = 0; i < value_count; ++i)
    for (int count = 0; count < 16; count += 5) {
      record(shorts[i] << count);
      record(shorts[i] >> count);
      record((unsigned _BitInt(16))((_BitInt(16))shorts[i] >> count));
    }
  for (int i = 0; i < value_count; ++i)
    for (int count = 0; count < 32; count += 5) {
      record(longs[i] << count);
      record(longs[i] >> count);
      record((unsigned _BitInt(32))((_BitInt(32))longs[i] >> count));
    }
  for (int i = 0; i < value_count; ++i)
    for (int count = 0; count < 64; count += 5) {
      record(long_longs[i] << count);
      record(long_longs[i] >> count);
      record((unsigned _BitInt(64))((_BitInt(64))long_longs[i] >> count));
    }
  return checksum & 0x7FFF;
}
