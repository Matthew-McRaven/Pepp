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
// Copies records whose lifetimes do not overlap, so `coalesce` can give them one stack slot and remove the copy.
struct record {
  int values[8];
};

static int weighted_sum(struct record r) {
  return r.values[0] + 2 * r.values[1] + 3 * r.values[2] + 4 * r.values[3] + 5 * r.values[4] + 6 * r.values[5] +
         7 * r.values[6] + 8 * r.values[7];
}

static int sum_records(int n) {
  if (n % 2 != 0) {
    struct record first = {{n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6, n + 7}};
    const int sum = weighted_sum(first);
    struct record second = first;
    second.values[0] += 5;
    return sum + weighted_sum(second);
  } else {
    struct record third = {{n, n - 1, n - 2, n - 3, n - 4, n - 5, n - 6, n - 7}};
    return weighted_sum(third);
  }
}

int main(void) {
  int sum = 0;
  for (int n = 0; n < 10; ++n) sum += sum_records(n);
  return sum;
}
