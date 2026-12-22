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
// Loads and stores the same array elements repeatedly in nested loops.
static void insertion_sort(int *values, int count) {
  for (int i = 1; i < count; ++i) {
    const int key = values[i];
    int j = i - 1;
    while (j >= 0 && values[j] > key) {
      values[j + 1] = values[j];
      --j;
    }
    values[j + 1] = key;
  }
}

int main(void) {
  int values[10] = {34, -7, 23, 0, 91, 15, -42, 8, 56, 3};
  insertion_sort(values, 10);
  int weighted = 0;
  for (int i = 0; i < 10; ++i) weighted += (i + 1) * values[i];
  return weighted;
}
