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
// Divides 16-bit, 32-bit and 64-bit integers from tables. `cc` lowers each `/` and `%` to a compiler-rt call.
static const struct {
  unsigned short dividend, divisor;
} shorts[] = {{65535, 7}, {40000, 255}, {50000, 40001}, {9, 10}};

static const struct {
  unsigned _BitInt(32) dividend, divisor;
} longs[] = {{4000000000, 7}, {4294967295, 65537}, {70000, 70001}, {3000000000, 99999}};

static const struct {
  unsigned long long dividend, divisor;
} unsigned_long_longs[] = {
    {0xFEDCBA9876543211, 10}, {0x123456789ABCDEF0, 0x500000007}, {0x8000000000000000, 3}, {5, 0x10000000000}};

static const struct {
  long long dividend, divisor;
} long_longs[] = {
    {-0x123456789ABCDEF0, 10}, {0x123456789ABCDEF0, -0x500000007}, {-0x4000000000000000, -3}, {-5, 0x10000000000}};

static unsigned short checksum;

static unsigned short xor_parts(unsigned long long value) {
  return (unsigned short)(value ^ value >> 16 ^ value >> 32 ^ value >> 48);
}

static void record(unsigned long long quotient, unsigned long long remainder) {
  checksum = (unsigned short)(checksum * 3u ^ xor_parts(quotient) ^ xor_parts(remainder));
}

int main(void) {
  // The four tables have equal lengths.
  const int count = sizeof shorts / sizeof shorts[0];
  for (int i = 0; i < count; ++i)
    record(shorts[i].dividend / shorts[i].divisor, shorts[i].dividend % shorts[i].divisor);
  for (int i = 0; i < count; ++i) record(longs[i].dividend / longs[i].divisor, longs[i].dividend % longs[i].divisor);
  for (int i = 0; i < count; ++i)
    record(unsigned_long_longs[i].dividend / unsigned_long_longs[i].divisor,
           unsigned_long_longs[i].dividend % unsigned_long_longs[i].divisor);
  for (int i = 0; i < count; ++i)
    record((unsigned long long)(long_longs[i].dividend / long_longs[i].divisor),
           (unsigned long long)(long_longs[i].dividend % long_longs[i].divisor));
  return checksum & 0x7FFF;
}
