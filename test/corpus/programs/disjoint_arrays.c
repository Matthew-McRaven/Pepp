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
// Compares the frames of arrays in disjoint and in overlapping scopes. `inline` would merge static functions into main.
int sum_disjoint(void) {
  int sum = 0;
  {
    int a[64];
    for (int i = 0; i < 64; ++i) a[i] = i;
    for (int i = 0; i < 64; ++i) sum += a[i];
  }
  {
    int b[64];
    for (int i = 0; i < 64; ++i) b[i] = 2 * i;
    for (int i = 0; i < 64; ++i) sum += b[i];
  }
  {
    int c[64];
    for (int i = 0; i < 64; ++i) c[i] = 64 - i;
    for (int i = 0; i < 64; ++i) sum += c[i];
  }
  return sum;
}

int sum_overlapping(void) {
  int a[64], b[64], c[64];
  for (int i = 0; i < 64; ++i) a[i] = i;
  for (int i = 0; i < 64; ++i) b[i] = 2 * i;
  for (int i = 0; i < 64; ++i) c[i] = 64 - i;
  int sum = 0;
  for (int i = 0; i < 64; ++i) sum += a[i];
  for (int i = 0; i < 64; ++i) sum += b[i];
  for (int i = 0; i < 64; ++i) sum += c[i];
  return sum;
}

int main(void) { return sum_disjoint() + sum_overlapping(); }
