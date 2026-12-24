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

#include "core/compile/ir_ssa/transforms/available_loads.hpp"
#include <algorithm>
#include <expected>
#include <ranges>
#include <span>

namespace pepp::tc::ssa {
namespace {

// A load or store makes a value available only if it covers exactly the location's bytes.
bool covers_exactly(const AliasAnalysis &aliases, const MemoryLocation &access, const MemoryLocation &location) {
  return access.size == location.size && aliases.alias(access, location) == AliasResult{Aliasing::MustAlias, 0};
}

// Returns true if a write may change the location, including every write through an unresolved address.
bool may_write(const AliasAnalysis &aliases, const std::optional<MemoryLocation> &written,
               const MemoryLocation &location) {
  return !written || aliases.alias(*written, location).aliasing != Aliasing::NoAlias;
}

// A point stopping the search without a value.
struct Clobbered {};
// The value available at a point, or nullopt if the search continues above it.
using SearchStep = std::expected<std::optional<AvailableValue>, Clobbered>;

// Returns Clobbered if the instruction may change the location or defines its base. A volatile access makes no value
// available.
SearchStep search_instruction(const SearchState &state, const Ins &ins, const MemoryLocation &location) {
  const TmpID base = base_tmp(location.address);
  // AliasAnalysis requires a base to hold one value, so end the search at its definition.
  if (base && ins.to == Ref::tmp(base)) return std::unexpected(Clobbered{});
  switch (ins.op.op) {
  // A replaced load is no longer a Load, so the search finds its value again higher up.
  case Op::Load: {
    const auto read = location_of(state, *read_access(ins));
    if (!is_volatile(ins.op) && read && covers_exactly(state.aliases, *read, location))
      return AvailableValue{ins.to, ins.op};
    return std::nullopt;
  }
  case Op::Store: {
    const auto written = location_of(state, *write_access(ins));
    if (!is_volatile(ins.op) && written && covers_exactly(state.aliases, *written, location))
      return AvailableValue{ins.args[0], std::nullopt};
    else if (may_write(state.aliases, written, location)) return std::unexpected(Clobbered{});
    return std::nullopt;
  }
  case Op::Blit:
    if (may_write(state.aliases, location_of(state, *write_access(ins)), location)) return std::unexpected(Clobbered{});
    return std::nullopt;
  case Op::Call: [[fallthrough]];
  case Op::Vaarg: [[fallthrough]];
  case Op::Vastart:
    if (state.aliases.escapes(location.address)) return std::unexpected(Clobbered{});
    return std::nullopt;
  default: return std::nullopt;
  }
}

// Returns the source of the location's bytes if the instruction is a blit writing all of them from a resolved address,
// or nullopt.
std::optional<MemoryLocation> blit_source(const SearchState &state, const Ins &ins, const MemoryLocation &location) {
  if (ins.op.op != Op::Blit) return std::nullopt;
  const auto written = location_of(state, *write_access(ins));
  if (!written) return std::nullopt;
  const AliasResult overlap = state.aliases.alias(location, *written);
  if (overlap.aliasing != Aliasing::MustAlias || overlap.distance < 0 ||
      static_cast<u64>(overlap.distance) + location.size > written->size)
    return std::nullopt;
  auto ret = location_of(state, {read_access(ins)->address, static_cast<u32>(location.size)});
  // Add as u64, since signed overflow is undefined.
  if (ret)
    ret->address.offset = static_cast<i64>(static_cast<u64>(ret->address.offset) + static_cast<u64>(overlap.distance));
  return ret;
}

// Searches the parameters at the block's top. Returns Clobbered if the search cannot continue into the predecessors.
SearchStep search_top(const SearchState &state, const Block &block, const MemoryLocation &location) {
  const TmpID base = base_tmp(location.address);
  if (base && std::ranges::contains(block.params, base)) return std::unexpected(Clobbered{});
  for (const AddedParam &param : state.added_params[block.id])
    if (param.location == location) return param.available;
  const auto preds = state.cfg.preds(&block);
  // The start block has no predecessor, and an unreachable one has no value to pass.
  if (preds.empty() || !std::ranges::all_of(preds, [&](const Block *pred) { return state.cfg.is_reachable(pred); }))
    return std::unexpected(Clobbered{});
  return std::nullopt;
}

// Whether a search uses or skips the values of loads.
enum class LoadValues : u8 { Use, Skip };

// Searches the instructions above a point, stopping at a value or a clobber. Returns nullopt on reaching a lower bound
// in the point's block. Callers may skip loads, since loads write nothing. At a blit writing the whole location,
// searches for the blit's source instead, taking the values of loads and following single incoming edges until it
// returns a value or Clobbered.
SearchStep search_instructions(const SearchState &state, SearchPoint point, std::size_t first, LoadValues loads) {
  bool past_blit = false;
  SearchStep ret;
  // Ends, since each step moves up one instruction or to the only predecessor. No jump targets the start block, so
  // these steps form no cycle among reachable blocks.
  while (ret && !*ret && (point.index > first || past_blit)) {
    if (point.index > first) {
      const Ins &ins = point.block->ins[--point.index];
      if (const auto source = blit_source(state, ins, point.location)) {
        point.location = *source;
        first = 0;
        loads = LoadValues::Use;
        past_blit = true;
      } else if (loads == LoadValues::Use || ins.op.op != Op::Load)
        ret = search_instruction(state, ins, point.location);
    } else if (ret = search_top(state, *point.block, point.location); ret && !*ret) {
      // The search adds no block parameter for a blit's source, so it fails at a join.
      if (state.incoming_edge_counts[point.block->id] != 1) ret = std::unexpected(Clobbered{});
      else {
        point.block = state.cfg.preds(point.block).front();
        point.index = point.block->ins.size();
      }
    }
  }
  return ret;
}

// Returns the value from above a point in its block, parameters included, or nullopt if the predecessors must supply
// it.
SearchStep search_block(const SearchState &state, const SearchPoint &point) {
  SearchStep ret = search_instructions(state, point, 0, LoadValues::Use);
  if (ret && !*ret) ret = search_top(state, *point.block, point.location);
  return ret;
}

// Returns the predecessors eligible for an inserted load. Each has a lower loop weight than the block, and jumps only
// to a join from which execution always reaches the block.
std::vector<Block *> find_load_preds(const SearchState &state, const Block &block) {
  const Block *join = &block;
  while (state.incoming_edge_counts[join->id] == 1 && state.cfg.preds(join).front()->jump.successors().size() == 1)
    join = state.cfg.preds(join).front();
  std::vector<Block *> ret;
  for (Block *pred : state.cfg.preds(join))
    if (pred->jump.successors().size() == 1 && state.loops.loop_weight(pred) < state.loops.loop_weight(&block))
      ret.push_back(pred);
  return ret;
}

// Searches every path backward from a load for the value of its location. A path also ends at a predecessor where the
// caller allows an inserted load. Returns nullopt if a path lacks the value.
std::optional<SearchResult> search_backward(const SearchState &state, const SearchPoint &load, LoadValues dominated,
                                            std::span<Block *const> load_preds) {
  Block &block = *load.block;
  SearchResult ret;
  const SearchStep above = search_block(state, load);
  if (!above) return std::nullopt;
  else if (*above) {
    ret.above = **above;
    return ret;
  }
  std::vector<Block *> worklist;
  const auto inherit = [&](Block &to) {
    ret.inherited.push_back(&to);
    const auto preds = state.cfg.preds(&to);
    worklist.insert(worklist.end(), preds.begin(), preds.end());
  };
  inherit(block);
  // Indexed by Block::id.
  std::vector<bool> searched(state.added_params.size());
  while (!worklist.empty()) {
    Block &next = *worklist.back();
    worklist.pop_back();
    if (searched[next.id]) continue;
    searched[next.id] = true;
    if (std::ranges::contains(load_preds, &next)) {
      ret.load_preds.push_back(&next);
      continue;
    }
    // A loop leads back to the load's block. Search only below the load there, since the search above it already ran. A
    // blit copying the location's bytes back may carry the load's own value to the back edge.
    const bool is_load_block = &next == &block;
    const bool is_dominated = is_load_block || state.dominators.properly_dominates(&block, &next);
    const LoadValues loads = is_dominated ? dominated : LoadValues::Use;
    const std::size_t first = is_load_block ? load.index + 1 : 0;
    SearchStep step = search_instructions(state, {&next, next.ins.size(), load.location}, first, loads);
    if (step && !*step && !is_load_block) step = search_top(state, next, load.location);
    if (!step) return std::nullopt;
    else if (*step) ret.end_values.emplace(next.id, **step);
    else if (!is_load_block) inherit(next);
  }
  return ret;
}

} // namespace

std::optional<MemoryLocation> location_of(const SearchState &state, const MemoryAccess &access) {
  if (access.address.is_tmp())
    if (const auto it = state.inserted_addresses.find(access.address.tmp_id()); it != state.inserted_addresses.end())
      return MemoryLocation{it->second, access.size};
  if (const auto resolved = state.offsets.resolve(access.address)) return MemoryLocation{*resolved, access.size};
  return std::nullopt;
}

std::optional<SearchResult> search_for_value(const SearchState &state, const SearchPoint &load) {
  const std::vector<Block *> load_preds = find_load_preds(state, *load.block);
  for (const std::span<Block *const> allowed_preds : {std::span<Block *const>{}, std::span<Block *const>{load_preds}})
    for (const LoadValues dominated : {LoadValues::Skip, LoadValues::Use})
      if (auto ret = search_backward(state, load, dominated, allowed_preds)) return ret;
  return std::nullopt;
}

std::vector<AvailableValue> available_values(const SearchResult &result) {
  std::vector<AvailableValue> ret;
  if (result.above) ret.push_back(*result.above);
  for (const AvailableValue &available : result.end_values | std::views::values) ret.push_back(available);
  return ret;
}

} // namespace pepp::tc::ssa
