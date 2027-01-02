#pragma once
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
#include <array>
#include <span>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// Callers must call compile() after the last add() and before next_state() or values(). Sequences must not be empty.
class AhoCorasick {
public:
  static constexpr i32 root = 0;

  AhoCorasick();
  void add(std::span<const u8> sequence, i64 value);
  void compile();
  bool empty() const { return nodes.size() == 1; }
  i32 next_state(i32 state, u8 byte) const;
  // Returns the values of the sequences ending at the state, in ascending order and without duplicates.
  std::span<const i64> values(i32 state) const;

private:
  struct TrieNode {
    std::vector<i64> values;
    i32 suffix_link = -1;
    i32 first_child = -1;
    i32 next_sibling = -1;
    u8 ch = 0;
  };

  i32 find_child(i32 node, u8 ch) const;
  i32 add_child(i32 node, u8 ch);

  // Most trie nodes have only one child. The root uses a dense table because
  // it is visited for almost every input byte; other edges are stored sparsely.
  std::array<i32, 256> root_children;
  std::vector<TrieNode> nodes;
};

} // namespace pepp::bts
