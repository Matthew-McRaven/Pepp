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

#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

// A construct rejected by lowering for now.
struct Unimplemented {
  SourceSite site;
  // The text following "sorry, unimplemented: lowering " in the diagnostic, a view of a string literal.
  std::string_view construct;
};

// The blocks reached by 'break' and 'continue' in one loop or switch (C23 6.8.6.3p2, 6.8.6.2p2). A switch reuses the
// continue block of the enclosing loop, and has none outside a loop.
struct BreakContinue {
  ssa::Block *break_block;
  ssa::Block *continue_block;
};

struct FunctionState {
  FunctionState(ModuleState &module_state, ssa::Function &fn)
      : module_state(module_state), builder(fn), start(builder.new_block({})), function_symbol(fn.name) {
    builder.switch_to_block(start);
  }

  const DataLayout &layout() const { return module_state.module.layout; }

  ModuleState &module_state;
  ssa::Builder builder;
  // Receives the alloc of every slot.
  ssa::Block *start;
  bts::StringID function_symbol;
  // The address of the stack slot of each automatic object, by entity.
  std::unordered_map<EntityID, ssa::Ref, pepp::handle_hash<EntityID>> slots;
  // The number of allocs at the front of the start block, where promote looks for them.
  u32 allocations = 0;
  // The block of each label, by identifier. A goto before its label creates the block.
  std::unordered_map<IdentID, ssa::Block *, pepp::handle_hash<IdentID>> labels;
  // The jump targets of the loops and switches enclosing the statement being lowered. The innermost is last.
  std::vector<BreakContinue> break_continue_stack;
  // The block ending in the switch being lowered. Case and default labels append to its jump. Null outside a switch.
  ssa::Block *switch_block = nullptr;
};

} // namespace pepp::tc::c
