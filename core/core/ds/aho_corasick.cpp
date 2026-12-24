/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 * File extracted from the mold linker from v2.42.1 (a tag). Changes:
 * - Adjusted includes and namespaces to fit this project.
 * - Replaced find() and its early exit with next_state() and values().
 * - Kept every value of a node, not only the largest.
 * - Moved the creation of the root into a new constructor.
 * - Removed can_handle() and the glob anchors, so a sequence may hold any byte.
 *
 * MIT License
 * Copyright (c) 2023 Rui Ueyama
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/ds/aho_corasick.hpp"
#include <algorithm>
#include <queue>

AhoCorasick::AhoCorasick() : nodes(1) { root_children.fill(-1); }

i32 AhoCorasick::find_child(i32 node, u8 ch) const {
  if (node == 0) return root_children[ch];

  for (i32 i = nodes[node].first_child; i != -1; i = nodes[i].next_sibling)
    if (nodes[i].ch == ch) return i;
  return -1;
}

i32 AhoCorasick::add_child(i32 node, u8 ch) {
  if (i32 child = find_child(node, ch); child != -1) return child;

  i32 child = nodes.size();
  i32 sibling = nodes[node].first_child;
  nodes.emplace_back();
  nodes[child].next_sibling = sibling;
  nodes[child].ch = ch;
  nodes[node].first_child = child;

  if (node == 0) root_children[ch] = child;
  return child;
}

i32 AhoCorasick::next_state(i32 state, u8 byte) const {
  for (i32 j = state; j != -1; j = nodes[j].suffix_link)
    if (i32 child = find_child(j, byte); child != -1) return child;
  return root;
}

std::span<const i64> AhoCorasick::values(i32 state) const { return nodes[state].values; }

void AhoCorasick::add(std::span<const u8> sequence, i64 value) {
  i32 idx = root;
  for (u8 c : sequence) idx = add_child(idx, c);
  nodes[idx].values.push_back(value);
}

void AhoCorasick::compile() {
  // A failure link may refer to any node at the previous depth, so failure
  // links must be constructed breadth-first.
  std::queue<i32> queue;
  for (i32 child = nodes[0].first_child; child != -1; child = nodes[child].next_sibling) {
    nodes[child].suffix_link = 0;
    queue.push(child);
  }

  while (!queue.empty()) {
    i32 idx = queue.front();
    queue.pop();

    std::vector<i64> &node_values = nodes[idx].values;
    std::ranges::sort(node_values);
    const auto duplicates = std::ranges::unique(node_values);
    node_values.erase(duplicates.begin(), duplicates.end());

    for (i32 child = nodes[idx].first_child; child != -1; child = nodes[child].next_sibling) {
      i32 suffix = nodes[idx].suffix_link;
      while (suffix != 0 && find_child(suffix, nodes[child].ch) == -1) suffix = nodes[suffix].suffix_link;

      if (i32 next = find_child(suffix, nodes[child].ch); next != -1) suffix = next;

      nodes[child].suffix_link = suffix;
      const std::vector<i64> &inherited = nodes[suffix].values;
      nodes[child].values.insert(nodes[child].values.end(), inherited.begin(), inherited.end());
      queue.push(child);
    }
  }
}