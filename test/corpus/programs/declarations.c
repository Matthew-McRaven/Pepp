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
// Uses declarations, literals and initializers, mostly from C23, and returns one bit for each check that holds.
constexpr int count = 6;
static_assert(alignof(short) == 2 && u8'A' == 65 && L'A' == 65);

static const int table[count] = {[4] = 29, [1] = 15, 20};

enum color : unsigned char { RED, GREEN = 200, BLUE };

struct point {
  int x;
  int y;
};

inline int square(int n) { return n * n; }
extern int square(int n);

static int from_char(char) { return 1; }
static int from_int(int) { return 2; }
static int from_long(long) { return 3; }

#define TYPE_INDEX(value) _Generic((value), char: from_char, int: from_int, long: from_long)(value)

static int translate(struct point *p) {
  p->x += p->y;
  return p->x;
}

// Clang rejects `static` in a compound literal, but one at file scope has static storage without it.
static struct point *const static_point = &(struct point){3, 4};

static struct {
  char first;
  alignas(64) char second;
} over_aligned = {1, 2};

int main(void) {
  int sum = 0;
  for (register int i = 0; i < count; ++i) sum += table[i];

  auto wide = table[2] * 5000L;
  typeof_unqual(table[0]) copy = table[1];
  ++copy;
  char letter = 'a';
  alignas(2) char aligned[3] = {letter};
  const struct point zero = {};
  const enum color wrapped = (enum color)(table[1] + 256);
  const int first = translate(static_point);
  const int second = translate(static_point);

  const bool checks[] = {
      sum == 64,
      TYPE_INDEX(wide) == 3 && wide == 100000,
      copy == 16,
      TYPE_INDEX(letter) == 1 && TYPE_INDEX(table[1]) == 2,
      (typeof(sizeof 0))aligned % 2 == 0,
      translate(&(struct point){table[1], table[2]}) == 35,
      first == 7 && second == 11,
      zero.x == 0 && zero.y == 0,
      table[1] == 15 && table[2] == 20 && table[3] == 0 && table[4] == 29,
      sizeof wrapped == 1 && wrapped == 15 && BLUE == 201,
      square(table[1]) == 225,
      table[1] * 1'000 == 15000,
      (table[1] ^ 0b1010) == 5,
      (typeof(sizeof 0))&over_aligned.second % 64 == 0 && sizeof over_aligned == 128,
  };
  const int check_count = sizeof checks / sizeof checks[0];
  int result = 0;
  for (int i = 0; i < check_count; ++i) result |= checks[i] << i;
  return result;
}
