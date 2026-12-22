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

#include "core/compile/ir_ssa/transforms/redundant_loads.hpp"
#include <algorithm>
#include <array>
#include <expected>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by RedundantLoadsCounter minus first_pass_counter.
constexpr std::array<std::string_view, 2> counter_names{"loads_replaced", "block_params_inserted"};
static_assert(counter_names.size() == std::to_underlying(RedundantLoadsCounter::Count) - first_pass_counter,
              "eliminate_redundant_loads: name every RedundantLoadsCounter");

// A value holding the bytes of a location.
struct AvailableValue {
  Ref value;
  // The operation of the load producing the value, or nullopt for a stored value. For a block parameter, the operation
  // common to every value found by the search adding the parameter, or nullopt if they differ.
  std::optional<Operation> load_op;
};

// A block parameter added by the pass, holding the location's value at the top of its block.
struct AddedParam {
  MemoryLocation location;
  AvailableValue available;
};

// One run of the pass over a function. The analyses predate the pass, so a new temporary has no entry in them.
struct PassState {
  const ControlFlowGraph &cfg;
  const BaseOffsets &offsets;
  const AliasAnalysis &aliases;
  // Indexed by Block::id.
  std::vector<u32> incoming_edges;
  // Indexed by Block::id.
  std::vector<std::vector<AddedParam>> added_params;
};

// Returns the bytes accessed through an address, or nullopt if the address does not resolve (e.g., undef).
std::optional<MemoryLocation> location_of(const BaseOffsets &offsets, Ref address, u64 size) {
  if (const auto resolved = offsets.resolve(address)) return MemoryLocation{*resolved, size};
  return std::nullopt;
}

// Returns true if an access covers exactly the bytes of the location.
bool covers_exactly(const AliasAnalysis &aliases, const MemoryLocation &access, const MemoryLocation &location) {
  return access.size == location.size && aliases.alias(access, location) == AliasResult{Aliasing::MustAlias, 0};
}

// Returns true if a write may change the location, including every write through an unresolved address.
bool may_write(const AliasAnalysis &aliases, const std::optional<MemoryLocation> &written,
               const MemoryLocation &location) {
  return !written || aliases.alias(*written, location).aliasing != Aliasing::NoAlias;
}

// A point stopping the search, where the location may change or has no value.
struct Clobbered {};
// The value available at a point, or nullopt if the search continues above it.
using SearchStep = std::expected<std::optional<AvailableValue>, Clobbered>;

// Returns the temporary serving as the base of an address, or the null TmpID.
TmpID base_tmp(const BaseOffset &address) {
  const auto *base = std::get_if<TmpID>(&address.base);
  return base ? *base : TmpID{};
}

// Returns the value made available by the instruction, nullopt if the search continues above it, or Clobbered if the
// location may change there or its base is defined there.
SearchStep search_instruction(const PassState &state, const Ins &ins, const MemoryLocation &location) {
  const TmpID base = base_tmp(location.address);
  // AliasAnalysis requires a base to hold one value, so end the search at its definition.
  if (base && ins.to == Ref::tmp(base)) return std::unexpected(Clobbered{});
  switch (ins.op.op) {
  // A replaced load is no longer a Load. The search passes it and finds its value again higher up.
  case Op::Load: {
    const auto read = location_of(state.offsets, ins.args[0], load_store_size(ins));
    if (!is_volatile(ins.op) && read && covers_exactly(state.aliases, *read, location))
      return AvailableValue{ins.to, ins.op};
    return std::nullopt;
  }
  case Op::Store: {
    const auto written = location_of(state.offsets, ins.args[1], load_store_size(ins));
    if (!is_volatile(ins.op) && written && covers_exactly(state.aliases, *written, location))
      return AvailableValue{ins.args[0], std::nullopt};
    else if (may_write(state.aliases, written, location)) return std::unexpected(Clobbered{});
    return std::nullopt;
  }
  case Op::Blit:
    if (may_write(state.aliases, location_of(state.offsets, ins.args[1], ins.op.size()), location))
      return std::unexpected(Clobbered{});
    return std::nullopt;
  case Op::Call: [[fallthrough]];
  case Op::Vaarg: [[fallthrough]];
  case Op::Vastart:
    if (state.aliases.escapes(location.address)) return std::unexpected(Clobbered{});
    return std::nullopt;
  default: return std::nullopt;
  }
}

// Searches a range of the block's instructions from the bottom up, stopping at the first to make a value available or
// clobber the location.
SearchStep search_instructions(const PassState &state, const Block &block, std::size_t first, std::size_t end,
                               const MemoryLocation &location) {
  SearchStep ret;
  for (std::size_t i = end; i > first && ret && !*ret; --i) ret = search_instruction(state, block.ins[i - 1], location);
  return ret;
}

// Returns the value of a parameter already added at the block's top. Returns nullopt if the search continues into the
// predecessors, and Clobbered if it cannot continue.
SearchStep search_top(const PassState &state, const Block &block, const MemoryLocation &location) {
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

// The values found by a successful search.
struct SearchResult {
  // The value found in the load's block, either before the load or in a parameter at the block's top.
  std::optional<AvailableValue> above;
  // The blocks inheriting the value at their top from predecessors, the load's block first.
  std::vector<Block *> inherited;
  // The values found at block ends, keyed by Block::id.
  std::map<u32, AvailableValue> end_values;
};

// Searches every path backward from a load for the value of its location. Returns nullopt if some path lacks the value.
// Changes nothing.
std::optional<SearchResult> search_backward(const PassState &state, Block &block, std::size_t index,
                                            const MemoryLocation &location) {
  SearchResult ret;
  SearchStep above = search_instructions(state, block, 0, index, location);
  if (above && !*above) above = search_top(state, block, location);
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
    // A loop leads back to the load's block. Search only below the load there, since the search above it already ran,
    // and the load gives no value to itself.
    const bool is_load_block = &next == &block;
    SearchStep step = search_instructions(state, next, is_load_block ? index + 1 : 0, next.ins.size(), location);
    if (step && !*step && !is_load_block) step = search_top(state, next, location);
    if (!step) return std::nullopt;
    else if (*step) ret.end_values.emplace(next.id, **step);
    else if (!is_load_block) inherit(next);
  }
  return ret;
}

std::vector<AvailableValue> available_values(const SearchResult &result) {
  std::vector<AvailableValue> ret;
  if (result.above) ret.push_back(*result.above);
  for (const AvailableValue &available : result.end_values | std::views::values) ret.push_back(available);
  return ret;
}

// Returns the class required by a temporary or floating-point constant. Returns nullopt for undef, which every class
// accepts, and for other constants, which any integer class accepts.
std::optional<ValueClass> required_class(const Function &fn, Ref value) {
  if (value.is_tmp()) return fn.tmps[value.index].cls;
  const Con &con = fn.cons[value.index];
  if (std::holds_alternative<float>(con.value)) return ValueClass::F32;
  else if (std::holds_alternative<double>(con.value)) return ValueClass::F64;
  return std::nullopt;
}

// The operation replacing a load.
struct Replacement {
  Operation op;
  // The class of the operand, and of any block parameter joining the values.
  ValueClass cls;
};

// Returns one operation converting every value to the load's result, or nullopt if no single operation can.
std::optional<Replacement> choose_replacement(const Function &fn, const c::DataLayout &layout, const Ins &load,
                                              std::span<const AvailableValue> values) {
  const auto integer_operand_class =
      is_extending(load) ? promoted_class(load.op.type(), layout) : integer_class(size_of(load.cls));
  // Start from the class of an integer operand, which a temporary or floating-point constant overrides.
  ValueClass cls = integer_operand_class.value();
  for (const AvailableValue &available : values)
    if (const auto required = required_class(fn, available.value)) cls = *required;
  const auto readable = [&](const AvailableValue &available) {
    const auto required = required_class(fn, available.value);
    return required ? required == cls : available.value == undef || is_integer(cls);
  };
  if (!std::ranges::all_of(values, readable)) return std::nullopt;
  // A load with this operation and class produced each value, so a copy keeps the extension.
  else if (cls == load.cls &&
           std::ranges::all_of(values, [&](const AvailableValue &available) { return available.load_op == load.op; }))
    return Replacement{Op::Copy, cls};
  else if (is_extending(load) ? cls != integer_operand_class : size_of(cls) != size_of(load.cls)) return std::nullopt;
  return Replacement{load_replacement(load, cls), cls};
}

// The value of a load, joined from every path.
struct Joined {
  Ref value;
  u64 params_inserted = 0;
};

// Returns the value at the load. If the values differ, adds a parameter to each inherited block with several incoming
// edges, and an argument along each edge.
Joined join_values(Function &fn, PassState &state, const SearchResult &result, std::span<const AvailableValue> values,
                   const Block &block, const MemoryLocation &location, ValueClass cls) {
  const AvailableValue &first = values.front();
  // If every path ends at one value, that value dominates the load.
  if (std::ranges::all_of(values, [&](const AvailableValue &available) { return available.value == first.value; }))
    return {first.value};
  const bool same_op =
      std::ranges::all_of(values, [&](const AvailableValue &available) { return available.load_op == first.load_op; });
  Builder builder(fn);
  Joined ret;
  // Indexed by Block::id. Null for a block without a new parameter.
  std::vector<Ref> params(fn.blocks.size());
  for (Block *to : result.inherited)
    if (state.incoming_edges[to->id] > 1) {
      params[to->id] = builder.append_block_param(to, cls);
      state.added_params[to->id].push_back({location, {params[to->id], same_op ? first.load_op : std::nullopt}});
      ++ret.params_inserted;
    }
  // Returns the value at the end of a block, following single incoming edges upward to a found value or new parameter.
  const auto value_at_end = [&](const Block *at) {
    while (!result.end_values.contains(at->id) && !params[at->id]) at = state.cfg.preds(at).front();
    const auto found = result.end_values.find(at->id);
    return found != result.end_values.end() ? found->second.value : params[at->id];
  };
  for (const Block *to : result.inherited)
    if (params[to->id])
      for (Block *pred : state.cfg.preds(to)) {
        const std::span<const BlockCall> successors = pred->jump.successors();
        for (std::size_t i = 0; i < successors.size(); ++i)
          if (successors[i].block == to) builder.append_argument(pred, i, value_at_end(pred));
      }
  ret.value = params[block.id] ? params[block.id] : value_at_end(state.cfg.preds(&block).front());
  return ret;
}

// Replaces a load if every path yields a value and one operation converts all of the values. Returns the number of
// block parameters added, or nullopt if the load stays.
std::optional<u64> replace_load(Function &fn, PassState &state, const c::DataLayout &layout, Block &block,
                                std::size_t index, const MemoryLocation &location) {
  Ins &load = block.ins[index];
  const std::optional<SearchResult> result = search_backward(state, block, index, location);
  if (!result) return std::nullopt;
  const std::vector<AvailableValue> values = available_values(*result);
  const auto replacement = choose_replacement(fn, layout, load, values);
  if (!replacement) return std::nullopt;
  const Joined joined = join_values(fn, state, *result, values, block, location, replacement->cls);
  load.op = replacement->op;
  load.args = {joined.value, Ref{}};
  return joined.params_inserted;
}

} // namespace

std::string_view redundant_loads_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

void eliminate_redundant_loads(Function &fn, const c::DataLayout &layout, PassContext *context) {
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  PassState state{cfg, offsets, aliases, count_incoming_edges(fn),
                  std::vector<std::vector<AddedParam>>(fn.blocks.size())};
  u64 replaced = 0;
  u64 inserted = 0;
  // Visit blocks in reverse postorder, so a later search finds the parameters added for earlier loads.
  for (Block *block : cfg.rpo)
    for (std::size_t i = 0; i < block->ins.size(); ++i) {
      const Ins &ins = block->ins[i];
      if (ins.op.op != Op::Load || is_volatile(ins.op)) continue;
      const auto location = location_of(offsets, ins.args[0], load_store_size(ins));
      if (!location) continue;
      if (const auto params_inserted = replace_load(fn, state, layout, *block, i, *location)) {
        ++replaced;
        inserted += *params_inserted;
      }
    }
  if (context) {
    context->count(fn, std::to_underlying(RedundantLoadsCounter::LoadsReplaced), replaced);
    context->count(fn, std::to_underlying(RedundantLoadsCounter::BlockParamsInserted), inserted);
  }
}

} // namespace pepp::tc::ssa
