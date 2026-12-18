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
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

// A construct rejected by lowering for now.
struct Unimplemented {
  SourceSite site;
  // The text following "sorry, unimplemented: lowering " in the diagnostic, a view of a string literal.
  std::string_view construct;
};

struct FunctionState {
  FunctionState(ssa::Module &module, ssa::Function &fn) : module(module), builder(fn), start(builder.new_block({})) {
    builder.switch_to_block(start);
  }

  ssa::Module &module;
  ssa::Builder builder;
  // Receives the alloc of every slot.
  ssa::Block *start;
  // The address of the stack slot of each automatic object, by entity.
  std::unordered_map<EntityID, ssa::Ref, pepp::handle_hash<EntityID>> slots;
  // The number of allocs at the front of the start block, where promote looks for them.
  u32 allocations = 0;
};

} // namespace pepp::tc::c
