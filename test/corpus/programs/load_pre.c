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
// Loads one global in every iteration of a loop, and another both in one arm of a branch and after the branch.
static int data[32];
static int scale;
static int limit;

// Needs a `do` loop, since `loadopt` inserts a load before a loop only if entering the loop always reaches the load.
static int weigh(const int *values, int n) {
  int sum = 0;
  int i = 0;
  do {
    sum += scale * values[i];
    ++i;
  } while (i < n);
  return sum;
}

static int pick(int flag) {
  int bonus = 0;
  if (flag) bonus = limit;
  return bonus + limit;
}

// Call through pointers, since `inline` would remove direct calls of such small functions.
int (*weigh_pointer)(const int *, int) = weigh;
int (*pick_pointer)(int) = pick;

int main(void) {
  const int count = sizeof data / sizeof data[0];
  for (int i = 0; i < count; ++i) data[i] = i * 7 % 23;
  int total = 0;
  for (int r = 1; r <= 4; ++r) {
    scale = r + 1;
    limit = 10 * r;
    total += weigh_pointer(data, count);
    total += pick_pointer(r & 1);
  }
  return total;
}
