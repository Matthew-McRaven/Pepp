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
// Passes, returns and assigns an 18-byte record, and passes a record of odd size.
struct record {
  int id;
  int values[8];
};

struct odd_record {
  char values[7];
};

static struct record make(int i) {
  struct record r;
  r.id = i;
  for (int j = 0; j < 8; ++j) r.values[j] = i * j;
  return r;
}

static struct record scale(struct record r) {
  r.id += 3;
  for (int j = 0; j < 8; ++j) r.values[j] *= 3;
  return r;
}

static int element(struct odd_record r, int i) { return r.values[i % 7]; }

// Call through pointers, since `inline` would remove direct calls of such small functions.
struct record (*make_pointer)(int) = make;
struct record (*scale_pointer)(struct record) = scale;
int (*element_pointer)(struct odd_record, int) = element;

int main(void) {
  int sum = 0;
  for (int i = 1; i <= 8; ++i) {
    struct record r = make_pointer(i);
    r = scale_pointer(r);
    sum += r.id;
    for (int j = 0; j < 8; ++j) sum += r.values[j];
  }
  for (int i = 0; i < 20; ++i) {
    struct odd_record r;
    for (int j = 0; j < 7; ++j) r.values[j] = (char)((i + j) % 26);
    sum += element_pointer(r, i);
  }
  return sum;
}
