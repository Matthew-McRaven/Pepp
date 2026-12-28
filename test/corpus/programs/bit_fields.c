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
// Packs signed and unsigned bit-fields of every integer width into records, updates them in place and reads them back.
struct reading {
  unsigned channel : 4;
  int offset : 7;
  _Bool valid : 1;
  unsigned long time : 27;
  int gain : 3;
  long long total : 37;
  unsigned char flags : 3;
};

static struct reading log[] = {
    {.channel = 9, .offset = -64, .valid = 1, .time = 0x5A5A5A5, .gain = -4, .total = -0x123456789LL, .flags = 5},
    {2, 63, 0, 1, 3, 0xFFFFFFFFFLL, 7},
};

// Folds each bit-field into a checksum, so a store that spills into a neighbor changes the result.
static unsigned checksum(struct reading reading, unsigned sum) {
  sum = sum * 31 + reading.channel;
  sum = sum * 31 + (unsigned)reading.offset;
  sum = sum * 31 + reading.valid;
  sum = sum * 31 + (unsigned)(reading.time % 10007);
  sum = sum * 31 + (unsigned)reading.gain;
  sum = sum * 31 + (unsigned)(reading.total % 10007);
  return (sum * 31 + reading.flags) & 0xFFFF;
}

static struct reading sample(int step) {
  struct reading reading = {step, step * 5, step & 4, .total = step * -100003LL, .flags = 1};
  reading.time = 9973ul * (unsigned)step;
  return reading;
}

int main(void) {
  const int count = sizeof log / sizeof log[0];
  unsigned sum = 0;
  for (int step = 0; step < 20; ++step) {
    struct reading *entry = &log[step % count];
    sum = checksum(*entry, sum);
    entry->channel += 3;
    --entry->offset;
    entry->valid ^= 1;
    entry->time <<= 1;
    entry->gain++;
    entry->total -= sample(step).total;
    // The assignment yields the 3 bits stored, not the value assigned.
    sum += (entry->flags = step);
    sum = checksum(sample(step), sum);
  }
  return (int)(sum % 10007);
}
