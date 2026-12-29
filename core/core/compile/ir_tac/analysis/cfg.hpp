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
#pragma once

#include <functional>
#include <span>
#include <vector>
#include "core/compile/ir_tac/function.hpp"
#include "core/ds/dynamic_bitset.hpp"
#include "core/ds/graph/vec_graph.hpp"

namespace pepp::tc::tac {

// Returns each successor's block in order, with duplicates. Throws std::logic_error if one is outside the function.
std::vector<Block *> successor_blocks(const Function &fn, const Terminator &terminator);

// Indexed by Block::id. Counts two successors of one terminator as two edges. Throws std::logic_error if a successor
// is outside the function.
std::vector<u32> count_incoming_edges(const Function &fn);

// Omits unreachable blocks. Throws std::logic_error if a reachable block has a successor outside the function.
std::vector<Block *> post_order(const Function &fn);
// The callback gives each block's successors in visiting order, and must return only blocks of the function.
std::vector<Block *> post_order(const Function &fn,
                                const std::function<std::vector<Block *>(const Block &)> &successors);

// A depth-first spanning tree of the reachable blocks, numbered in preorder.
struct SpanningTree {
  std::vector<Block *> blocks;
  // Indexed by preorder number, like blocks. The entry block has parent 0.
  std::vector<u32> parents;
  // Indexed by Block::id. 0 for the entry block and for an unreachable block.
  std::vector<u32> preorder_numbers;
};

// Throws std::logic_error if a reachable block has a successor outside the function.
SpanningTree build_spanning_tree(const Function &fn);

// Returns a bit set indexed by Block::id.
bts::DynamicBitset find_reachable_blocks(const Function &fn);

// One edge into a block. Two successors of one terminator form two edges.
struct IncomingEdge {
  Block *pred;
  // An index into pred->terminator.successors.
  std::size_t successor_index;

  // Returns the argument passed to the successor's parameter at the index.
  Ref incoming_value(std::size_t param) const { return pred->terminator.successors[successor_index].args[param]; }
};

// A change to the blocks or terminators invalidates the graph.
class ControlFlowGraph {
public:
  std::vector<Block *> rpo;

  // Throws std::logic_error if a successor is outside the function or a block is unreachable.
  explicit ControlFlowGraph(const Function &fn);
  // In layout order, each predecessor once. Throws std::out_of_range if Block::id is not less than the graph's block
  // count.
  std::span<Block *const> preds(const Block *block) const;
  // Returns the edges into the block in preds() and then successor order.
  std::vector<IncomingEdge> incoming_edges(const Block *block) const;
  // Returns the block's index in rpo.
  u32 rpo_number(const Block *block) const;

private:
  // Indexed by Block::id. Each edge points from a block to a predecessor.
  bts::VecGraph<Block *> _preds;
  // Indexed by Block::id.
  std::vector<u32> _rpo_numbers;
};

} // namespace pepp::tc::tac
