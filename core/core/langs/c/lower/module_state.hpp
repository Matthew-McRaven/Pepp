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

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/compile/ssa/module.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// A function defined or used in the unit.
struct UsedFunction {
  bts::StringID symbol;
  // The type at the first use.
  const FunctionType *type;
};

// The state shared by every function lowered into one Module.
struct ModuleState {
  ModuleState(const CompileContext &ctx, ssa::Module &module) : ctx(ctx), module(module) {}

  // Interns the identifier's text plus a suffix in the module. Returns the zero ID if the identifier is absent.
  bts::StringID intern_name(IdentID ident, std::string_view suffix = {}) {
    if (!ident) return {};
    return module.names.intern(std::string(ctx.idents().text(ident)).append(suffix));
  }

  // Returns the symbol of a function, interning it at the first use. Needed because a call may precede its callee's
  // definition, and a block-scope declaration may be the only declaration of a function.
  bts::StringID get_or_create_function_symbol(EntityID entity, IdentID name, const FunctionType &type) {
    const auto [entry, inserted] = symbols.try_emplace(entity);
    if (inserted) {
      entry->second = intern_name(name);
      used_functions.push_back({entry->second, &type});
    }
    return entry->second;
  }

  const CompileContext &ctx;
  ssa::Module &module;
  std::unordered_map<EntityID, bts::StringID, pepp::handle_hash<EntityID>> symbols;
  // In order of first use.
  std::vector<UsedFunction> used_functions;
};

} // namespace pepp::tc::c
