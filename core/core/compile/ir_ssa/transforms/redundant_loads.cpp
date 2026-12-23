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
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by RedundantLoadsCounter minus first_pass_counter.
constexpr std::array<std::string_view, 3> counter_names{"loads_replaced", "block_params_inserted", "loads_inserted"};
static_assert(counter_names.size() == std::to_underlying(RedundantLoadsCounter::Count) - first_pass_counter,
              "eliminate_redundant_loads: name every RedundantLoadsCounter");

// A value holding the bytes of a location.
struct AvailableValue {
  Ref value;
  // The producing load's operation, or nullopt for a stored value. For a block parameter, the operation shared by all
  // its joined values, or nullopt if their operations differ.
  std::optional<Operation> load_op;
};

// A block parameter added by the pass to hold a location's value.
struct AddedParam {
  MemoryLocation location;
  AvailableValue available;
};

// One run of the pass over a function. The analyses predate the pass and lack new temporaries.
struct PassState {
  const ControlFlowGraph &cfg;
  const DominatorTree &dominators;
  const LoopInfo &loops;
  const BaseOffsets &offsets;
  const AliasAnalysis &aliases;
  // Indexed by Block::id.
  std::vector<u32> incoming_edges;
  // Indexed by Block::id.
  std::vector<std::vector<AddedParam>> added_params;
  std::map<TmpID, BaseOffset> inserted_addresses{};
  u64 loads_replaced = 0;
  u64 loads_inserted = 0;
  u64 params_inserted = 0;
};

// Returns nullopt for an unresolved address (e.g., undef).
std::optional<MemoryLocation> location_of(const PassState &state, Ref address, u64 size) {
  if (address.is_tmp())
    if (const auto it = state.inserted_addresses.find(address.tmp_id()); it != state.inserted_addresses.end())
      return MemoryLocation{it->second, size};
  if (const auto resolved = state.offsets.resolve(address)) return MemoryLocation{*resolved, size};
  return std::nullopt;
}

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
SearchStep search_instruction(const PassState &state, const Ins &ins, const MemoryLocation &location) {
  const TmpID base = base_tmp(location.address);
  // AliasAnalysis requires a base to hold one value, so end the search at its definition.
  if (base && ins.to == Ref::tmp(base)) return std::unexpected(Clobbered{});
  switch (ins.op.op) {
  // A replaced load is no longer a Load, so the search finds its value again higher up.
  case Op::Load: {
    const auto read = location_of(state, ins.args[0], load_store_size(ins));
    if (!is_volatile(ins.op) && read && covers_exactly(state.aliases, *read, location))
      return AvailableValue{ins.to, ins.op};
    return std::nullopt;
  }
  case Op::Store: {
    const auto written = location_of(state, ins.args[1], load_store_size(ins));
    if (!is_volatile(ins.op) && written && covers_exactly(state.aliases, *written, location))
      return AvailableValue{ins.args[0], std::nullopt};
    else if (may_write(state.aliases, written, location)) return std::unexpected(Clobbered{});
    return std::nullopt;
  }
  case Op::Blit:
    if (may_write(state.aliases, location_of(state, ins.args[1], ins.op.size()), location))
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

// Returns where a blit copies the location's bytes from, if the instruction writes all of them and that address
// resolves.
std::optional<MemoryLocation> blit_source(const PassState &state, const Ins &ins, const MemoryLocation &location) {
  if (ins.op.op != Op::Blit) return std::nullopt;
  const auto written = location_of(state, ins.args[1], ins.op.size());
  if (!written) return std::nullopt;
  const AliasResult overlap = state.aliases.alias(location, *written);
  if (overlap.aliasing != Aliasing::MustAlias || overlap.distance < 0 ||
      static_cast<u64>(overlap.distance) + location.size > written->size)
    return std::nullopt;
  auto ret = location_of(state, ins.args[0], location.size);
  // Add as u64, since signed overflow is undefined.
  if (ret)
    ret->address.offset = static_cast<i64>(static_cast<u64>(ret->address.offset) + static_cast<u64>(overlap.distance));
  return ret;
}

// Whether a search takes the value of each load or skips the load.
enum class LoadValues : u8 { Use, Skip };

SearchStep search_above(const PassState &state, const Block &block, std::size_t end, const MemoryLocation &location);

// Searches a range of the block's instructions from the bottom up, stopping at a value or a clobber. Callers may skip
// loads, since loads write nothing. At a blit writing the whole location, returns search_above() for the source. That
// search takes the values of loads and may leave the range.
SearchStep search_instructions(const PassState &state, const Block &block, std::size_t first, std::size_t end,
                               const MemoryLocation &location, LoadValues loads) {
  SearchStep ret;
  for (std::size_t i = end; i > first && ret && !*ret; --i) {
    const Ins &ins = block.ins[i - 1];
    if (const auto source = blit_source(state, ins, location)) return search_above(state, block, i - 1, *source);
    else if (loads == LoadValues::Use || ins.op.op != Op::Load) ret = search_instruction(state, ins, location);
  }
  return ret;
}

// Searches the parameters at the block's top. Returns Clobbered if the search cannot continue into the predecessors.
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

SearchStep search_block(const PassState &state, const Block &block, std::size_t end, const MemoryLocation &location) {
  SearchStep ret = search_instructions(state, block, 0, end, location, LoadValues::Use);
  if (ret && !*ret) ret = search_top(state, block, location);
  return ret;
}

// Searches upward for the location's value, continuing only through blocks with one incoming edge. Returns Clobbered if
// it finds none.
SearchStep search_above(const PassState &state, const Block &block, std::size_t end, const MemoryLocation &location) {
  const SearchStep ret = search_block(state, block, end, location);
  if (!ret || *ret) return ret;
  else if (state.incoming_edges[block.id] != 1) return std::unexpected(Clobbered{});
  const Block &pred = *state.cfg.preds(&block).front();
  return search_above(state, pred, pred.ins.size(), location);
}

// The values reaching a load, and the predecessors needing an inserted load.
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

// Returns the predecessors eligible for an inserted load. Each has a lower loop weight than the block, and jumps only
// to a join from which execution always reaches the block.
std::vector<Block *> find_load_preds(const PassState &state, const Block &block) {
  const Block *join = &block;
  while (state.incoming_edges[join->id] == 1 && state.cfg.preds(join).front()->jump.successors().size() == 1)
    join = state.cfg.preds(join).front();
  std::vector<Block *> ret;
  for (Block *pred : state.cfg.preds(join))
    if (pred->jump.successors().size() == 1 && state.loops.loop_weight(pred) < state.loops.loop_weight(&block))
      ret.push_back(pred);
  return ret;
}

// Searches every path backward from a load for the value of its location, ending a path at each predecessor where the
// caller allows an inserted load. Returns nullopt if a path lacks the value.
std::optional<SearchResult> search_backward(const PassState &state, Block &block, std::size_t index,
                                            const MemoryLocation &location, LoadValues dominated,
                                            std::span<Block *const> load_preds) {
  SearchResult ret;
  const SearchStep above = search_block(state, block, index, location);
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
    const std::size_t first = is_load_block ? index + 1 : 0;
    SearchStep step = search_instructions(state, next, first, next.ins.size(), location, loads);
    if (step && !*step && !is_load_block) step = search_top(state, next, location);
    if (!step) return std::nullopt;
    else if (*step) ret.end_values.emplace(next.id, **step);
    else if (!is_load_block) inherit(next);
  }
  return ret;
}

// Returns the first successful search, or nullopt. Inserts loads only if every search without them fails. Either way,
// first skips the loads dominated by this load, and takes their values only if that fails. Above a blit, every search
// takes them.
std::optional<SearchResult> search_for_value(const PassState &state, Block &block, std::size_t index,
                                             const MemoryLocation &location) {
  const std::vector<Block *> load_preds = find_load_preds(state, block);
  for (const std::span<Block *const> allowed_preds : {std::span<Block *const>{}, std::span<Block *const>{load_preds}})
    for (const LoadValues dominated : {LoadValues::Skip, LoadValues::Use})
      if (auto ret = search_backward(state, block, index, location, dominated, allowed_preds)) return ret;
  return std::nullopt;
}

std::vector<AvailableValue> available_values(const SearchResult &result) {
  std::vector<AvailableValue> ret;
  if (result.above) ret.push_back(*result.above);
  for (const AvailableValue &available : result.end_values | std::views::values) ret.push_back(available);
  return ret;
}

// Returns nullopt for undef, accepted by every class, and for an integer or address constant, accepted by any integer
// class.
std::optional<ValueClass> required_class(const Function &fn, Ref value) {
  if (value.is_tmp()) return fn.tmps[value.index].cls;
  const Con &con = fn.cons[value.index];
  if (std::holds_alternative<float>(con.value)) return ValueClass::F32;
  else if (std::holds_alternative<double>(con.value)) return ValueClass::F64;
  return std::nullopt;
}

// How to replace a load, and how to load its value in a predecessor.
struct Replacement {
  Operation op;
  // The class of the operand, of any block parameter joining the values, and of any inserted load.
  ValueClass cls;
  Operation load_op;
};

// Returns nullopt if no single operation converts every value to the load's result.
std::optional<Replacement> choose_replacement(const Function &fn, const c::DataLayout &layout, const Ins &load,
                                              std::span<const AvailableValue> values) {
  if (values.empty()) return Replacement{Op::Copy, load.cls, load.op};
  const auto integer_operand_class =
      is_extending(load) ? promoted_class(load.op.type(), layout) : integer_class(size_of(load.cls));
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
    return Replacement{Op::Copy, cls, load.op};
  else if (is_extending(load) ? cls != integer_operand_class : size_of(cls) != size_of(load.cls)) return std::nullopt;
  // An untyped load reads as many bytes as its class holds, so a wider class needs the load's data type.
  const Operation load_op = size_of(cls) == load_store_size(load) ? Operation{Op::Load} : load.op;
  return Replacement{load_replacement(load, cls), cls, load_op};
}

// Returns the value at the load, adding parameters and arguments at joins if the values differ.
Ref join_values(Function &fn, PassState &state, const SearchResult &result, std::span<const AvailableValue> values,
                const Block &block, const MemoryLocation &location, ValueClass cls) {
  const AvailableValue &first = values.front();
  // If every path ends at one value, that value dominates the load.
  if (std::ranges::all_of(values, [&](const AvailableValue &available) { return available.value == first.value; }))
    return first.value;
  const bool same_op =
      std::ranges::all_of(values, [&](const AvailableValue &available) { return available.load_op == first.load_op; });
  Builder builder(fn);
  // Indexed by Block::id. Null for a block without a new parameter.
  std::vector<Ref> params(fn.blocks.size());
  for (Block *to : result.inherited)
    if (state.incoming_edges[to->id] > 1) {
      params[to->id] = builder.append_block_param(to, cls);
      state.added_params[to->id].push_back({location, {params[to->id], same_op ? first.load_op : std::nullopt}});
      ++state.params_inserted;
    }
  // Follows single incoming edges up to a found value or new parameter.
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
  return params[block.id] ? params[block.id] : value_at_end(state.cfg.preds(&block).front());
}

// Returns an operand holding a load's address for use in the builder's block. A temporary base must dominate that
// block.
Ref place_address(PassState &state, Builder &builder, Ref address, const BaseOffset &resolved,
                  const c::DataLayout &layout) {
  if (address.kind == RefKind::Con) return address;
  else if (const auto *symbol = std::get_if<bts::StringID>(&resolved.base))
    return builder.get_con(Con{SymbolAddress{*symbol, resolved.offset}});
  const TmpID base = base_tmp(resolved);
  if (!base) return builder.get_con(Con{resolved.offset});
  else if (resolved.offset == 0) return Ref::tmp(base);
  const Ref offset = builder.get_con(Con{resolved.offset});
  const Ref ret = builder.place(Op::Add, pointer_class(layout).value(), {Ref::tmp(base), offset});
  state.inserted_addresses.emplace(ret.tmp_id(), resolved);
  return ret;
}

// Replaces a load if every path yields a value and one operation converts them all. Then tries each inserted load,
// which may reuse an earlier value or need another load outside the next loop.
void replace_load(Function &fn, PassState &state, const c::DataLayout &layout, Block &block, std::size_t index,
                  const MemoryLocation &location) {
  std::optional<SearchResult> result = search_for_value(state, block, index, location);
  if (!result) return;
  const auto replacement = choose_replacement(fn, layout, block.ins[index], available_values(*result));
  if (!replacement) return;
  const Ref address = block.ins[index].args[0];
  Builder builder(fn);
  // Each inserted load, as its block and index in Block::ins.
  std::vector<std::pair<Block *, std::size_t>> inserted;
  for (Block *pred : result->load_preds) {
    builder.switch_to_block(pred);
    const Ref operand = place_address(state, builder, address, location.address, layout);
    const Ref value = builder.place(replacement->load_op, replacement->cls, {operand});
    result->end_values.emplace(pred->id, AvailableValue{value, replacement->load_op});
    inserted.emplace_back(pred, pred->ins.size() - 1);
  }
  const Ref value = join_values(fn, state, *result, available_values(*result), block, location, replacement->cls);
  Ins &load = block.ins[index];
  load.op = replacement->op;
  load.args = {value, Ref{}};
  ++state.loads_replaced;
  state.loads_inserted += inserted.size();
  for (const auto &[pred, position] : inserted) replace_load(fn, state, layout, *pred, position, location);
}

} // namespace

std::string_view redundant_loads_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

void eliminate_redundant_loads(Function &fn, const c::DataLayout &layout, PassContext *context) {
  const ControlFlowGraph cfg(fn);
  const DominatorTree dominators(fn, cfg);
  const LoopInfo loops(fn, cfg);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  PassState state{cfg,
                  dominators,
                  loops,
                  offsets,
                  aliases,
                  count_incoming_edges(fn),
                  std::vector<std::vector<AddedParam>>(fn.blocks.size())};
  // Visit blocks in reverse postorder, so a later search finds the parameters added for earlier loads.
  for (Block *block : cfg.rpo)
    for (std::size_t i = 0; i < block->ins.size(); ++i) {
      const Ins &ins = block->ins[i];
      if (ins.op.op != Op::Load || is_volatile(ins.op)) continue;
      if (const auto location = location_of(state, ins.args[0], load_store_size(ins)))
        replace_load(fn, state, layout, *block, i, *location);
    }
  if (context) {
    context->count(fn, std::to_underlying(RedundantLoadsCounter::LoadsReplaced), state.loads_replaced);
    context->count(fn, std::to_underlying(RedundantLoadsCounter::BlockParamsInserted), state.params_inserted);
    context->count(fn, std::to_underlying(RedundantLoadsCounter::LoadsInserted), state.loads_inserted);
  }
}

} // namespace pepp::tc::ssa
