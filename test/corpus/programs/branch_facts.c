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
// Tests one value repeatedly, so `gvn` can use its known value in the blocks which run only after a test succeeds.
static int xs[20];
static int ys[20];

int main(void) {
  const int count = sizeof xs / sizeof xs[0];
  for (int i = 0; i < count; ++i) {
    xs[i] = i % 9;
    ys[i] = 3 * i + 1;
  }
  int sum = 0;
  for (int i = 0; i < count; ++i) {
    const int x = xs[i];
    const int y = ys[i];
    if (x == 7) sum += x * y;
    if (x) {
      if (x != 0) sum += y;
      else sum += 1000;
    }
  }
  return sum;
}
