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
// Multiplies matrices whose dimensions are parameters, and walks a buffer through types whose sizes change at run time.

static int trace;

// Records the order in which size expressions are evaluated.
static int size(int n) {
  trace = (trace * 7 + n) % 9973;
  return n;
}

static void multiply(int rows, int inner, int columns, const int (*a)[inner], const int b[][columns],
                     int product[rows][columns]) {
  for (int i = 0; i < rows; ++i)
    for (int j = 0; j < columns; ++j) {
      product[i][j] = 0;
      for (int k = 0; k < inner; ++k) product[i][j] += a[i][k] * b[k][j];
    }
}

// Views the same bytes as rows of a different width in each iteration.
static unsigned walk(char *bytes, int length) {
  unsigned sum = 0;
  for (int width = 1; width <= 5; ++width) {
    typedef char row[size(width)];
    const int count = length / width;
    // 'row' keeps its size when 'width' changes.
    ++width;
    row *const first = (row *)bytes, *last = first + count;
    while (last-- != first) sum = sum * 3 + (unsigned)((*last)[0] + (last - first)) + sizeof *last;
    --width;
  }
  return sum;
}

// Function entry evaluates the sizes of every parameter, even an unused one.
static int plane_size(int n, char cube[size(4)][n][3], int[size(n)]) {
  return (int)(&cube[1][1][1] - &cube[0][0][0]) + (int)sizeof *cube;
}

// Only an operand of variably modified type is evaluated.
static int operators(int n, char (*rows)[n]) {
  int skipped = 0, evaluated = 0;
  typeof(++evaluated, rows) second = rows + 1;
  typeof(++skipped) unused = 0;
  const int bytes = (int)sizeof rows[++evaluated] + (int)sizeof(char[++evaluated]) + (int)_Alignof(char[++skipped]);
  auto cast = (char(*)[size(n + 1)])second;
  return bytes * 16 + evaluated * 4 + skipped + unused + (int)((char *)(cast + 1) - (char *)rows);
}

int main(void) {
  static const int a[2][3] = {{1, 2, 3}, {4, 5, 6}}, b[3][4] = {{1, 0, 2, 7}, {0, 3, 9, 4}, {5, 8, 6, 1}};
  int product[2][4];
  char bytes[60];
  unsigned sum = 0;
  multiply(2, 3, 4, a, b, product);
  for (int i = 0; i < 8; ++i) sum = sum * 7 + (unsigned)product[i / 4][i % 4];
  for (int i = 0; i < 60; ++i) bytes[i] = (char)(i * 5 % 101);
  sum = (sum + walk(bytes, 60)) & 0xFFFF;
  sum = sum * 3 + (unsigned)plane_size(5, (void *)bytes, (void *)bytes);
  sum = (sum * 3 + (unsigned)operators(6, (void *)bytes)) & 0xFFFF;
  return (int)((sum ^ (unsigned)trace) % 10007);
}
