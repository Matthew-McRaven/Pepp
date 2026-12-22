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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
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
#pragma once

#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// A block for each definition, chosen by global code motion. A parameter or pinned instruction never moves. Every other
// instruction moves to the block of least loop weight on the dominator tree path from the nearest common dominator of
// its uses up to the deepest block of its operands. Changing blocks, jumps, parameters or instructions invalidates the
// schedule.
// From Click, "Global Code Motion / Global Value Numbering", PLDI 1995.
class GlobalSchedule {
public:
  // Callers must pass a function in SSA form and analyses built from its current state. A definition need not dominate
  // its uses. Throws std::logic_error if the function has an unreachable block, or if no block is both dominated by a
  // definition's operands and a dominator of its uses (e.g., the operands are defined on separate branches).
  GlobalSchedule(const Function &fn, const ControlFlowGraph &cfg, const DominatorTree &dominators,
                 const LoopInfo &loops, const UseDefLists &lists);

  // Returns the block chosen for the temporary's definition. A parameter of the start block gets the start block, since
  // the signature lists it. Returns null for an undefined temporary, and for any other parameter or removable
  // instruction that no jump or kept instruction reads, directly or indirectly.
  Block *block_of(TmpID tmp) const;

private:
  // Indexed by TmpID.
  std::vector<Block *> _blocks;
};

} // namespace pepp::tc::ssa
