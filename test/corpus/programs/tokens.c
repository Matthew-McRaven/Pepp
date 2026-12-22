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
// Scans text with `switch` statements in a loop, and stores the values of `&&` and `||`.
static const char text[] = "x1 = 42 + y*(7 - 305);";

static int classify(char c) {
  switch (c) {
  case ' ': return 0;
  case '(':
  case ')':
  case ';': return 1;
  case '+':
  case '-':
  case '*':
  case '=': return 2;
  default: break;
  }
  const int is_digit = c >= '0' && c <= '9';
  const int is_letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  if (is_digit) return 3;
  return is_letter ? 4 : 5;
}

int main(void) {
  int operators = 0;
  int words = 0;
  int in_word = 0;
  int number = 0;
  int sum = 0;
  for (int i = 0; text[i] != '\0'; ++i) {
    const int kind = classify(text[i]);
    switch (kind) {
    case 3:
      if (!in_word) number = number * 10 + (text[i] - '0');
      break;
    case 4:
      if (!in_word) ++words;
      in_word = 1;
      break;
    default:
      operators += kind == 2;
      sum += number;
      number = 0;
      in_word = 0;
    }
  }
  return sum * 10 + operators * 100 + words;
}
