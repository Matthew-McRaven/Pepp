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

#include <map>
#include <optional>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"

namespace pepp::tc::ssa {

// A value holding the bytes of a location, after LLVM's AvailableValue.
struct AvailableValue {
  Ref value;
  // The producing load's operation, or nullopt for a stored value. A block parameter takes the operation shared by all
  // its joined values, or nullopt if they lack a shared one.
  std::optional<Operation> load_op;
};

// A block parameter added by redundant load elimination to hold a location's value.
struct AddedParam {
  MemoryLocation location;
  AvailableValue available;
};

// What a search reads about one function. The analyses predate any rewriting and lack new temporaries.
struct SearchState {
  const ControlFlowGraph &cfg;
  const DominatorTree &dominators;
  const LoopInfo &loops;
  const BaseOffsets &offsets;
  const AliasAnalysis &aliases;
  // Indexed by Block::id.
  std::vector<u32> incoming_edge_counts;
  // Indexed by Block::id.
  std::vector<std::vector<AddedParam>> added_params;
  std::map<TmpID, BaseOffset> inserted_addresses{};
};

// The start of a search for a location's value.
struct SearchPoint {
  Block *block;
  // An index into Block::ins of the first instruction below the point. Block::ins.size() is the block's end.
  std::size_t index;
  MemoryLocation location;
};

// The outcome of a successful search for a load's value.
struct SearchResult {
  // A value found on a straight line above the load, or in a parameter at the top of its block.
  std::optional<AvailableValue> above;
  // The blocks inheriting the value from their predecessors, the load's block first.
  std::vector<Block *> inherited;
  // The values available at block ends, keyed by Block::id.
  std::map<u32, AvailableValue> end_values;
  // The predecessors ending a path with an inserted load.
  std::vector<Block *> load_preds;
};

// Returns nullopt for an unresolved address (e.g., undef).
std::optional<MemoryLocation> location_of(const SearchState &state, const MemoryAccess &access);

// Returns the first successful search backward from a load, or nullopt. Lists predecessors for inserted loads only if
// every search without them fails. Either way, first skips the loads dominated by this load, and takes their values
// only if that fails. Above a blit, every search takes them.
std::optional<SearchResult> search_for_value(const SearchState &state, const SearchPoint &load);

// Returns every value found by a successful search.
std::vector<AvailableValue> available_values(const SearchResult &result);

} // namespace pepp::tc::ssa
