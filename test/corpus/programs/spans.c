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
// Passes local records by value. No record in one arm of the `if` is live in the other.
struct span {
  int start;
  int length;
  int step;
};

static int end_of(struct span s) { return s.start + s.length * s.step; }

static int cover(int whole, int a, int b) {
  int end;
  if (whole) {
    const struct span outer = {a, b, 2};
    struct span inner = outer;
    inner.start += 1;
    inner.length -= 2;
    end = 2 * end_of(outer) - end_of(inner);
  } else {
    struct span sparse;
    sparse.start = a;
    sparse.length = b - a;
    sparse.step = 3;
    end = end_of(sparse);
  }
  const struct span tail = {end, b, 1};
  return end_of(tail);
}

int main(void) {
  int total = 0;
  for (int i = 1; i < 10; ++i) total += cover(i % 2, i, 3 * i);
  return total;
}
