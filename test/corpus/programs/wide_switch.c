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
// Switches on 32-bit and 64-bit values with sparse cases, and on an `int` with dense cases starting below zero.
static const long longs[] = {-70000, -1, 0, 1, 70000, 100000, 65535, -65536};
// The low 32 bits of 705032704 and 5000000000 are equal.
static const long long long_longs[] = {-5000000000, 5000000000, 0, 705032704};

static int switch_long(long value) {
  switch (value) {
  case -70000: return 1;
  case -1: return 2;
  case 0: return 3;
  case 1: return 4;
  case 70000: return 5;
  case 100000: return 6;
  default: return 7;
  }
}

static int switch_long_long(long long value) {
  switch (value) {
  case -5000000000: return 1;
  case 5000000000: return 2;
  case 0: return 3;
  default: return 4;
  }
}

static int switch_int(int value) {
  switch (value) {
  case -3: return 11;
  case -2: return 5;
  case -1: return 7;
  case 0: return 2;
  case 1: return 3;
  case 2: return 13;
  default: return 1;
  }
}

int main(void) {
  const int long_count = sizeof longs / sizeof longs[0];
  const int long_long_count = sizeof long_longs / sizeof long_longs[0];
  int long_sum = 0;
  for (int i = 0; i < long_count; ++i) long_sum += (i + 1) * switch_long(longs[i]);
  int long_long_sum = 0;
  for (int i = 0; i < long_long_count; ++i) long_long_sum += (i + 1) * switch_long_long(long_longs[i]);
  int int_sum = 0;
  for (int i = -5; i < 5; ++i) int_sum += switch_int(i);
  return 100 * long_sum + 10 * long_long_sum + int_sum;
}
