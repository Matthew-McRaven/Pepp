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
#include <optional>
#include <span>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/available_loads.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/global_alias.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"

namespace pepp::tc::ssa {
namespace {

// One run of the pass over a function.
struct PassState {
  SearchState search;
  u64 loads_replaced = 0;
  u64 loads_inserted = 0;
  u64 params_inserted = 0;
};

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
    if (state.search.incoming_edge_counts[to->id] > 1) {
      params[to->id] = builder.append_block_param(to, cls);
      state.search.added_params[to->id].push_back({location, {params[to->id], same_op ? first.load_op : std::nullopt}});
      ++state.params_inserted;
    }
  // Follows single incoming edges up to a found value or new parameter.
  const auto value_at_end = [&](const Block *at) {
    while (!result.end_values.contains(at->id) && !params[at->id]) at = state.search.cfg.preds(at).front();
    const auto found = result.end_values.find(at->id);
    return found != result.end_values.end() ? found->second.value : params[at->id];
  };
  for (const Block *to : result.inherited)
    if (params[to->id])
      for (const auto &[pred, target] : state.search.cfg.incoming_edges(to))
        builder.append_argument(pred, target, value_at_end(pred));
  return params[block.id] ? params[block.id] : value_at_end(state.search.cfg.preds(&block).front());
}

// Returns an operand holding a load's address for use in the builder's block. A temporary base must dominate that
// block.
Ref place_address(PassState &state, Builder &builder, Ref address, const BaseOffset &resolved,
                  const c::DataLayout &layout) {
  if (address.kind == RefKind::Con) return address;
  else if (const bts::StringID symbol = base_symbol(resolved))
    return builder.get_con(Con{SymbolAddress{symbol, resolved.offset}});
  const TmpID base = base_tmp(resolved);
  if (!base) return builder.get_con(Con{resolved.offset});
  else if (resolved.offset == 0) return Ref::tmp(base);
  const Ref offset = builder.get_con(Con{resolved.offset});
  const Ref ret = builder.place(Op::Add, pointer_class(layout).value(), {Ref::tmp(base), offset});
  state.search.inserted_addresses.emplace(ret.tmp_id(), resolved);
  return ret;
}

// Replaces a load if every path yields a value and one operation converts them all. Then tries each inserted load,
// which may reuse an earlier value or need another load outside the next loop.
void replace_load(Function &fn, PassState &state, const c::DataLayout &layout, const SearchPoint &point) {
  const auto &[block, index, location] = point;
  std::optional<SearchResult> result = search_for_value(state.search, point);
  if (!result) return;
  const auto replacement = choose_replacement(fn, layout, block->ins[index], available_values(*result));
  if (!replacement) return;
  const Ref address = block->ins[index].args[0];
  Builder builder(fn);
  std::vector<SearchPoint> inserted;
  for (Block *pred : result->load_preds) {
    builder.switch_to_block(pred);
    const Ref operand = place_address(state, builder, address, location.address, layout);
    const Ref value = builder.place(replacement->load_op, replacement->cls, {operand});
    result->end_values.emplace(pred->id, AvailableValue{value, replacement->load_op});
    inserted.push_back({pred, pred->ins.size() - 1, location});
  }
  const Ref value = join_values(fn, state, *result, available_values(*result), *block, location, replacement->cls);
  Ins &load = block->ins[index];
  load.op = replacement->op;
  load.args = {value, Ref{}};
  ++state.loads_replaced;
  state.loads_inserted += inserted.size();
  for (const SearchPoint &added : inserted) replace_load(fn, state, layout, added);
}

void replace_function_loads(Function &fn, const c::DataLayout &layout, const GlobalAliasAnalysis &globals,
                            PassContext *context) {
  const ControlFlowGraph cfg(fn);
  const DominatorTree dominators(fn, cfg);
  const LoopInfo loops(fn, cfg);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout, &globals);
  PassState state{{cfg, dominators, loops, offsets, aliases, count_incoming_edges(fn),
                   std::vector<std::vector<AddedParam>>(fn.blocks.size())}};
  // Visit blocks in reverse postorder, so a later search finds the parameters added for earlier loads.
  for (Block *block : cfg.rpo)
    for (std::size_t i = 0; i < block->ins.size(); ++i) {
      const Ins &ins = block->ins[i];
      if (ins.op.op != Op::Load || is_volatile(ins.op)) continue;
      if (const auto location = location_of(state.search, *read_access(ins)))
        replace_load(fn, state, layout, {block, i, *location});
    }
  if (context) {
    context->count(fn, RedundantLoadsCounter::LoadsReplaced, state.loads_replaced);
    context->count(fn, RedundantLoadsCounter::BlockParamsInserted, state.params_inserted);
    context->count(fn, RedundantLoadsCounter::LoadsInserted, state.loads_inserted);
  }
}

} // namespace

void eliminate_redundant_loads(Module &module, PassContext *context) {
  // Rewriting a function never invalidates the analysis. The pass adds no store and reuses only values already loaded
  // or stored, so no further address escapes.
  const GlobalAliasAnalysis globals(module);
  for (const auto &fn : module.functions) replace_function_loads(*fn, module.layout, globals, context);
}

} // namespace pepp::tc::ssa
