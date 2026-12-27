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
// Sorts and compares 64-bit integers. Some pairs differ only in the high word, and some only in the low word.
static long long values[] = {
    0x100000000, -1, 0x7FFFFFFF00000000, 5, -0x100000000, 0x80000000, 3, -0x7FFFFFFFFFFFFFFF - 1,
};

int main(void) {
  const int count = sizeof values / sizeof values[0];
  for (int i = 1; i < count; ++i) {
    const long long value = values[i];
    int j = i;
    for (; j > 0 && value < values[j - 1]; --j) values[j] = values[j - 1];
    values[j] = value;
  }
  int signed_count = 0;
  int unsigned_count = 0;
  for (int i = 0; i < count; ++i)
    for (int j = i + 1; j < count; ++j) {
      if (values[i] < values[j]) ++signed_count;
      if ((unsigned long long)values[i] < (unsigned long long)values[j]) ++unsigned_count;
    }
  return 100 * signed_count + unsigned_count;
}
