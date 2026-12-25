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
// Loads a global or a record field in each loop's condition. Only the last loop changes the loaded value.
struct queue {
  int total;
  int count;
  int items[8];
};

static struct queue queue = {0, 5, {4, -7, 19, 2, 11}};
static int limit = 12;

static void add_items(struct queue *q) {
  for (int i = 0; i < q->count; ++i) q->total += q->items[i];
}

static int count_multiples(int step) {
  int found = 0;
  for (int i = step; i < limit; i += step) ++found;
  return found;
}

static void remove_items(struct queue *q) {
  while (q->count > 2) {
    --q->count;
    q->total -= q->items[q->count];
  }
}

int main(void) {
  add_items(&queue);
  const int sum = queue.total;
  remove_items(&queue);
  return sum * 100 + count_multiples(2) * 10 + count_multiples(5) + queue.total;
}
