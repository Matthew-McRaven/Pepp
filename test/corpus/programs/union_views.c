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
// Writes a 32-bit member of a union and reads it back through an array of bytes.
union word {
  unsigned _BitInt(32) value;
  unsigned char bytes[4];
};

static const unsigned _BitInt(32) values[] = {0x12345678, 0x89ABCDEF, 0x00FF80FF, 0xFFFFFFFF};

static int sum_bytes(unsigned _BitInt(32) value) {
  union word word;
  word.value = value;
  return word.bytes[0] + word.bytes[1] + word.bytes[2] + word.bytes[3];
}

int main(void) {
  const int count = sizeof values / sizeof values[0];
  int sum = 0;
  for (int i = 0; i < count; ++i) sum += sum_bytes(values[i]);
  return sum;
}
