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
// Adds the same two values in both arms of an `if`. `gvn` merges the additions, so `simpljmp` can remove the branch.
struct pair {
  int a;
  int b;
};

static struct pair pairs[20];

int main(void) {
  const int count = sizeof pairs / sizeof pairs[0];
  for (int i = 0; i < count; ++i) {
    pairs[i].a = 3 * i;
    pairs[i].b = i * i;
  }
  int total = 0;
  for (int i = 0; i < count; ++i) {
    const int a = pairs[i].a;
    const int b = pairs[i].b;
    int sum;
    if (a < b) sum = a + b;
    else sum = b + a;
    total += sum;
  }
  return total;
}
