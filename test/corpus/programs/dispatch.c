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
// Calls each function of a constant table in turn, through a varying index.
static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
static int mul(int a, int b) { return a * b; }
static int xor(int a, int b) { return a ^ b; }

static int (*const functions[])(int, int) = {add, sub, mul, xor};

int main(void) {
  const int count = sizeof functions / sizeof functions[0];
  int accumulator = 1;
  int largest = accumulator;
  for (int i = 0; i < 24; ++i) {
    accumulator = functions[i % count](accumulator, i % 5 + 1);
    if (accumulator > largest) largest = accumulator;
  }
  return largest;
}
