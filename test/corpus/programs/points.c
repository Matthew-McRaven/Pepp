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
// Passes, copies and returns small local records.
struct point {
  int x;
  int y;
};

struct rect {
  struct point min;
  struct point max;
};

static struct point add(struct point a, struct point b) {
  struct point sum = {a.x + b.x, a.y + b.y};
  return sum;
}

static struct rect bounds(const struct point *points, int count) {
  struct rect box = {points[0], points[0]};
  for (int i = 1; i < count; ++i) {
    const struct point p = points[i];
    if (p.x < box.min.x) box.min.x = p.x;
    if (p.y < box.min.y) box.min.y = p.y;
    if (p.x > box.max.x) box.max.x = p.x;
    if (p.y > box.max.y) box.max.y = p.y;
  }
  return box;
}

int main(void) {
  struct point path[5] = {{2, 3}, {-4, 1}, {6, -2}, {0, 7}, {3, 3}};
  const struct point offset = {10, 10};
  for (int i = 0; i < 5; ++i) path[i] = add(path[i], offset);
  const struct rect box = bounds(path, 5);
  return (box.max.x - box.min.x) * (box.max.y - box.min.y);
}
