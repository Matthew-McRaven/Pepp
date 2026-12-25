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
// Inserts, finds and deletes keys in a binary search tree of pooled nodes, and checksums an in-order walk.
#define POOL_SIZE 40
#define KEY_LIMIT 101

struct node {
  int key;
  struct node *left;
  struct node *right;
};

struct summary {
  int count;
  int height;
  int previous_key;
  bool ordered;
  long checksum;
};

static struct node pool[POOL_SIZE];
// The free list links its nodes through `right`.
static struct node *free_list;

static void pool_init(void) {
  free_list = nullptr;
  for (int i = POOL_SIZE - 1; i >= 0; --i) {
    pool[i].right = free_list;
    free_list = &pool[i];
  }
}

// Returns a leaf holding the key, or null if the pool is empty.
static struct node *node_new(int key) {
  struct node *n = free_list;
  if (n) {
    free_list = n->right;
    n->key = key;
    n->left = nullptr;
    n->right = nullptr;
  }
  return n;
}

static void node_free(struct node *n) {
  n->right = free_list;
  free_list = n;
}

// Returns the link to the node with the key, or the null link where the key belongs.
static struct node **find_link(struct node **link, int key) {
  while (*link && (*link)->key != key) link = key < (*link)->key ? &(*link)->left : &(*link)->right;
  return link;
}

// Returns false if the key is already present or the pool is empty.
static bool insert(struct node **root, int key) {
  struct node **link = find_link(root, key);
  if (*link) return false;
  *link = node_new(key);
  return *link != nullptr;
}

// Returns false if the key is absent.
static bool erase(struct node **root, int key) {
  struct node **link = find_link(root, key);
  struct node *victim = *link;
  if (!victim) return false;
  if (victim->left && victim->right) {
    // The successor has no left child. Copy its key here, and unlink its node instead.
    link = &victim->right;
    while ((*link)->left) link = &(*link)->left;
    victim->key = (*link)->key;
    victim = *link;
  }
  *link = victim->left ? victim->left : victim->right;
  node_free(victim);
  return true;
}

static void walk(const struct node *n, int depth, struct summary *s) {
  if (!n) return;
  walk(n->left, depth + 1, s);
  if (n->key <= s->previous_key) s->ordered = false;
  s->previous_key = n->key;
  ++s->count;
  if (depth > s->height) s->height = depth;
  s->checksum = (s->checksum * 31 + n->key * 16 + depth) % 32749;
  walk(n->right, depth + 1, s);
}

// Returns a checksum of the tree's keys and shape, or -1 if the keys are out of order.
static int summarize(const struct node *root) {
  struct summary s = {0, 0, -1, true, 0};
  walk(root, 1, &s);
  if (!s.ordered) return -1;
  return (int)((s.checksum * 31 + s.count * 64 + s.height) % 32749);
}

int main(void) {
  struct node *root = nullptr;
  pool_init();

  // Insert more keys than the pool holds, so the later insertions fail.
  int key = 50;
  int inserted = 0;
  for (int i = 0; i < 60; ++i) {
    if (insert(&root, key)) ++inserted;
    key = (key * 11 + 7) % KEY_LIMIT;
  }
  long sum = summarize(root);

  int erased = 0;
  for (int k = 0; k < KEY_LIMIT; k += 3)
    if (erase(&root, k)) ++erased;
  if (erase(&root, root->key)) ++erased;
  sum = (sum * 31 + summarize(root)) % 32749;

  // Reuse the freed nodes.
  for (int k = KEY_LIMIT - 1; k > 0; k -= 7)
    if (insert(&root, k)) ++inserted;

  int found = 0;
  for (int k = 0; k < KEY_LIMIT; k += 2)
    if (*find_link(&root, k)) found += k;

  sum = (sum * 31 + summarize(root)) % 32749;
  sum = (sum * 31 + inserted * 100 + erased) % 32749;
  return (int)((sum * 31 + found) % 32749);
}
