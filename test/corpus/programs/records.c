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
// Indexes an array of records in a loop, so computing each element address multiplies the index by the record size.
struct item {
  int weight;
  int value;
  char tag;
};

static struct item items[] = {
    {3, 40, 'a'}, {5, 70, 'b'}, {9, 15, 'a'}, {2, 25, 'c'}, {7, 90, 'b'},
    {4, 35, 'c'}, {1, 10, 'a'}, {8, 60, 'b'}, {6, 55, 'c'}, {2, 20, 'a'},
};

int main(void) {
  const int count = sizeof items / sizeof items[0];
  int light_value = 0;
  for (int i = 0; i < count; ++i)
    if (items[i].weight < 6) light_value += items[i].value;
  int tagged_weight = 0;
  for (int i = 0; i < count; ++i)
    if (items[i].tag == 'a') tagged_weight += items[i].weight;
  return light_value * 10 + tagged_weight;
}
