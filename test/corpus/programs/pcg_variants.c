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

/* Calls functions of https://github.com/imneme/pcg-c at commit 83252d9c23df, under the MIT license in
   data/about/dep/pcg-c.txt. */

// Draws random 64-bit numbers, with 64-bit remainders, products and shifts, and inline functions.

// No standard type has exactly 32 bits on both Pep/10 and an LP64 host.
typedef unsigned _BitInt(32) uint32_t;
typedef unsigned long long uint64_t;

#include "pcg_variants/pcg_variants.h"

// Gives each inline function an external definition, as src/*.c does upstream.
extern inline uint32_t pcg_rotr_32(uint32_t value, unsigned int rot);
extern inline uint64_t pcg_output_rxs_m_xs_64_64(uint64_t state);
extern inline uint64_t pcg_output_xsl_rr_rr_64_64(uint64_t state);
extern inline void pcg_setseq_64_step_r(struct pcg_state_setseq_64 *rng);
extern inline void pcg_setseq_64_srandom_r(struct pcg_state_setseq_64 *rng, uint64_t initstate, uint64_t initseq);
extern inline uint64_t pcg_setseq_64_rxs_m_xs_64_random_r(struct pcg_state_setseq_64 *rng);
extern inline uint64_t pcg_setseq_64_rxs_m_xs_64_boundedrand_r(struct pcg_state_setseq_64 *rng, uint64_t bound);
extern inline uint64_t pcg_setseq_64_xsl_rr_rr_64_random_r(struct pcg_state_setseq_64 *rng);

static unsigned short checksum;

static void record(uint64_t value) {
  int i;
  for (i = 0; i < 4; i++) {
    checksum = (unsigned short)(checksum * 31 + (unsigned short)value);
    value >>= 16;
  }
}

// boundedrand_r rejects almost half of the numbers drawn for the last bound.
static const uint64_t bounds[] = {2, 6, 52, 1000000007, 0x100000001, 0x8000000000000001};

int main(void) {
  struct pcg_state_setseq_64 rng;
  int i, j;
  pcg_setseq_64_srandom_r(&rng, 42, 54);
  for (i = 0; i < 6; i++) record(pcg_setseq_64_rxs_m_xs_64_random_r(&rng));
  for (i = 0; i < 6; i++) record(pcg_setseq_64_xsl_rr_rr_64_random_r(&rng));
  for (i = 0; i < 6; i++)
    for (j = 0; j < 4; j++) record(pcg_setseq_64_rxs_m_xs_64_boundedrand_r(&rng, bounds[i]));
  return checksum & 0x7FFF;
}
