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
// Counts primes in an array of bits, with 32-bit loop counters which are truncated to 16 bits for each access.

#define SIEVE_MAX 1000UL
#define SIEVE_BYTES ((unsigned int)((SIEVE_MAX >> 4) + 2UL))

// One bit per odd number, so bit i stands for 2 * i + 1.
static unsigned char composite_bits[SIEVE_BYTES];

static unsigned long sieve(unsigned long limit) {
  unsigned int b;
  unsigned long p, n, count;

  if (limit < 2UL) return 0UL;
  if (limit > SIEVE_MAX) limit = SIEVE_MAX;
  for (b = 0; b < SIEVE_BYTES; b++) composite_bits[b] = 0;

  for (p = 3UL; p * p <= limit; p += 2UL) {
    unsigned int pidx = (unsigned int)(p >> 1);
    if (composite_bits[pidx >> 3] & (unsigned char)(1u << (pidx & 7u))) continue;
    for (n = p * p; n <= limit; n += p << 1) {
      unsigned int nidx = (unsigned int)(n >> 1);
      composite_bits[nidx >> 3] |= (unsigned char)(1u << (nidx & 7u));
    }
  }

  count = 1UL; // 2 is prime
  for (n = 3UL; n <= limit; n += 2UL) {
    unsigned int nidx = (unsigned int)(n >> 1);
    if (!(composite_bits[nidx >> 3] & (unsigned char)(1u << (nidx & 7u)))) count++;
  }
  return count;
}

int main(void) {
  static const unsigned long limits[] = {1UL, 2UL, 100UL, 1000UL};
  unsigned long checksum = 0UL;
  int i;
  for (i = 0; i < sizeof limits / sizeof limits[0]; i++) checksum = checksum * 31UL + sieve(limits[i]);
  return (int)checksum;
}
