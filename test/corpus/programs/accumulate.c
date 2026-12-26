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
// Adds along a linked list and combines integers by exclusive-or, each by a recursive call outside tail position.
struct node {
  int value;
  struct node *next;
};

static struct node nodes[40];

static int sum(const struct node *node) {
  if (!node) return 0;
  return node->value + sum(node->next);
}

static int xor_to(int n) {
  if (n == 0) return 0;
  return n ^ xor_to(n - 1);
}

int main(void) {
  const int count = sizeof nodes / sizeof nodes[0];
  for (int i = 0; i < count; ++i) {
    nodes[i].value = (i + 1) * (i + 1);
    nodes[i].next = i + 1 < count ? &nodes[i + 1] : 0;
  }
  return sum(nodes) + xor_to(100);
}
