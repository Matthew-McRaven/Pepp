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

#include "core/compile/ir_ssa/analysis/call_graph.hpp"
#include <algorithm>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/graph/strongly_connected_components.hpp"

namespace pepp::tc::ssa {

namespace {
// Returns a direct call's callee symbol, or the null ID for any other instruction.
bts::StringID callee_symbol(const Function &fn, const Ins &ins) {
  if (ins.op.op != Op::Call) return {};
  const SymbolAddress *address = symbol_address(fn, ins.args[0]);
  return address && address->offset == 0 ? address->symbol : bts::StringID{};
}

// Passes the symbol of each direct callee to the first callback, and the symbol of every other address among the
// function's operands to the second.
template <typename F, typename G> void for_each_symbol_use(const Function &fn, F &&on_call, G &&on_address) {
  const auto visit = [&](Ref ref) {
    if (const SymbolAddress *address = symbol_address(fn, ref)) on_address(address->symbol);
  };
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins) {
      if (const bts::StringID callee = callee_symbol(fn, ins)) {
        on_call(callee);
        for (const Ref arg : fn.calls[ins.args[1].index].args) visit(arg);
      } else for_each_operand(fn, ins, visit);
    }
    visit(block->jump.arg);
    for (const BlockCall &target : block->jump.successors())
      for (const Ref arg : target.args) visit(arg);
  }
}

// Calls f on the symbol of each address in the data definitions.
template <typename F> void for_each_address_use(std::span<const DataDefinition> data, F &&f) {
  for (const DataDefinition &definition : data)
    for (const DataItem &item : definition.items)
      if (const auto *value = std::get_if<DataValue>(&item))
        if (const auto *address = std::get_if<SymbolAddress>(&value->value.value)) f(address->symbol);
}
} // namespace

CallGraph::CallGraph(const Module &module) {
  for (u32 index = 0; index < module.functions.size(); ++index)
    _nodes.emplace(module.functions[index]->name,
                   CallGraphNode{.index = index, .function = module.functions[index].get()});

  const auto mark_address_taken = [&](bts::StringID symbol) {
    if (const auto found = _nodes.find(symbol); found != _nodes.end()) found->second.address_taken = true;
  };
  // (caller, callee) pairs of indices into Module::functions.
  std::vector<std::pair<u32, u32>> edges;
  for (u32 caller = 0; caller < module.functions.size(); ++caller) {
    const auto add_edge = [&](bts::StringID callee) {
      const auto found = _nodes.find(callee);
      if (found == _nodes.end()) return;
      edges.emplace_back(caller, found->second.index);
      ++found->second.direct_calls;
    };
    for_each_symbol_use(*module.functions[caller], add_edge, mark_address_taken);
  }
  for_each_address_use(module.data, mark_address_taken);

  const VecGraph<u32> calls(module.functions.size(), edges);
  const VecGraph<u32> components = strongly_connected_components(calls);
  std::vector<std::pair<u32, Function *>> members;
  for (u32 component = 0; component < components.size(); ++component) {
    const std::span<const u32> indices = components.successors(component);
    for (const u32 index : indices) {
      Function &fn = *module.functions[index];
      members.emplace_back(component, &fn);
      _nodes.at(fn.name).recursive = indices.size() > 1 || std::ranges::contains(calls.successors(index), index);
    }
  }
  _components = VecGraph<Function *>(components.size(), members);
}

Function *CallGraph::direct_callee(const Function &caller, const Ins &ins) const {
  const auto found = _nodes.find(callee_symbol(caller, ins));
  return found != _nodes.end() ? found->second.function : nullptr;
}

} // namespace pepp::tc::ssa
