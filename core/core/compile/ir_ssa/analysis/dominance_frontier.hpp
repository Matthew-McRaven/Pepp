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

#include <span>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/graph/vec_graph.hpp"

namespace pepp::tc::ssa {

// A change to the blocks or terminators invalidates the frontiers.
class DominanceFrontier {
public:
  DominanceFrontier(const Function &fn, const ControlFlowGraph &cfg, const DominatorTree &tree);

  // Returns in layout order the blocks with a predecessor dominated by the argument, excluding those the argument
  // properly dominates. Empty for an unreachable block, which is also in no frontier.
  std::span<Block *const> find(const Block *block) const;

private:
  // Indexed by Block::id. Each edge points from a block to a member of its frontier.
  bts::VecGraph<Block *> _frontiers;
};

} // namespace pepp::tc::ssa
