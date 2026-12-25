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
// Calls small helpers, some from several places.
static int max(int a, int b) { return a > b ? a : b; }
static int min(int a, int b) { return a < b ? a : b; }
static int clamp(int x, int lo, int hi) { return max(lo, min(x, hi)); }
static int distance(int a, int b) { return a > b ? a - b : b - a; }

int main(void) {
  int samples[8] = {-12, 40, 7, 300, -250, 18, 99, 0};
  int total = 0;
  for (int i = 0; i < 8; ++i) total += clamp(samples[i], -100, 100);
  int spread = 0;
  for (int i = 1; i < 8; ++i)
    spread = max(spread, distance(clamp(samples[i], -100, 100), clamp(samples[i - 1], -100, 100)));
  return total + spread;
}
