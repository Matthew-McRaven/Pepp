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
// Computes with `char` values, which promote to `int`, then narrows the results back to bytes.
static const char message[] = "observability";

static char rotate(char c, int shift) { return (char)('a' + (c - 'a' + shift) % 26); }

static int is_vowel(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u'; }

int main(void) {
  char rotated[sizeof message];
  unsigned char checksum = 0;
  int vowels = 0;
  for (int i = 0; message[i] != '\0'; ++i) {
    rotated[i] = rotate(message[i], 13);
    checksum = (unsigned char)(checksum * 31 + rotated[i]);
    vowels += is_vowel(rotated[i]);
  }
  return checksum * 16 + vowels;
}
