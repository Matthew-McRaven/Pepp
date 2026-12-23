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
#include <unordered_map>
#include "core/compile/ir_ssa/module.hpp"
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// Returns a direct call's callee symbol, or the null ID for any other instruction.
bts::StringID callee_symbol(const Function &fn, const Ins &ins);

// The direct calls between the functions of a Module. Adding or removing a function, or changing a use of its symbol,
// invalidates the graph.
class CallGraph {
public:
  explicit CallGraph(const Module &module);

  std::size_t component_count() const noexcept { return _components.size(); }
  // Returns the functions of a strongly connected component. A call between two components goes from the higher index
  // to the lower, so visit indices in ascending order to reach callees first.
  std::span<Function *const> component(u32 index) const { return _components.successors(index); }
  // Returns the callee of a direct call from the caller. Returns null if the Module lacks the callee's body, or for any
  // other instruction.
  Function *direct_callee(const Function &caller, const Ins &ins) const;

  // The queries below throw std::out_of_range if the Module lacks a function with the argument's name.

  u32 direct_call_count(const Function &fn) const { return node(fn).direct_calls; }
  // Returns true if a chain of direct calls leads from the function back to itself.
  bool is_recursive(const Function &fn) const { return node(fn).recursive; }
  // Returns true if the Module uses the function's symbol other than as the callee of a direct call. A call to a
  // nonzero offset from the symbol is not direct.
  bool has_address_taken(const Function &fn) const { return node(fn).address_taken; }

private:
  struct CallGraphNode {
    // Index in Module::functions.
    u32 index = 0;
    Function *function = nullptr;
    u32 direct_calls = 0;
    bool recursive = false;
    bool address_taken = false;
  };

  const CallGraphNode &node(const Function &fn) const { return _nodes.at(fn.name); }

  // Keyed by Function::name.
  std::unordered_map<bts::StringID, CallGraphNode, handle_hash<bts::StringID>> _nodes;
  // Each edge points from a component to one of its functions.
  VecGraph<Function *> _components;
};

} // namespace pepp::tc::ssa
