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

#include <array>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/compile/ir_tac/builder.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/lower/lower_error.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/stack_slot.hpp"

namespace pepp::tc::c {

// The blocks reached by 'break' and 'continue' in one loop or switch (C23 6.8.6.3p2, 6.8.6.2p2). A switch reuses the
// continue block of the enclosing loop, and has none outside a loop.
struct BreakContinue {
  tac::Block *break_block;
  tac::Block *continue_block;
};

struct FunctionState {
  FunctionState(ModuleState &module_state, tac::Function &fn)
      : module_state(module_state), fn(fn), builder(fn), entry(fn.new_block({})) {
    builder.switch_to_block(entry);
  }

  const DataLayout &layout() const { return module_state.module.subtarget.layout; }

  ModuleState &module_state;
  tac::Function &fn;
  tac::Builder builder;
  tac::Block *entry;
  // The alloc of every slot. lower_function places them at the front of the entry block.
  std::vector<tac::Ins> allocs;
  // Each pair rounds up an over-aligned slot's address. lower_function places the pairs after allocs, last slot first.
  std::vector<std::array<tac::Ins, 2>> roundings;
  // The stack slot of each automatic object, by entity.
  std::unordered_map<EntityID, StackSlot, bts::handle_hash<EntityID>> object_slots;
  // The address of the size_t slot of each evaluated size expression.
  std::unordered_map<const Expression *, tac::Ref> size_slots;
  // The block of each label, by identifier. A goto before its label creates the block.
  std::unordered_map<IdentID, tac::Block *, bts::handle_hash<IdentID>> labels;
  // The jump targets of the loops and switches enclosing the statement being lowered. The innermost is last.
  std::vector<BreakContinue> break_continue_stack;
  // The block ending in the switch being lowered, where case and default labels add successors. Null outside a switch.
  tac::Block *switch_block = nullptr;
  // The blocks calling a '_Noreturn' function, which control never leaves.
  std::unordered_set<const tac::Block *> noreturn_blocks;
};

} // namespace pepp::tc::c
