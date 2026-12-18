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
#include "core/compile/ssa/module.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"

namespace pepp::tc::c {

// The state shared by every function lowered into one Module.
struct ModuleState {
  ModuleState(const CompileContext &ctx, ssa::Module &module) : ctx(ctx), module(module) {}

  // Interns the identifier's text plus a suffix in the module. Returns the zero ID if the identifier is absent.
  bts::StringID intern_name(IdentID ident, std::string_view suffix = {}) {
    if (!ident) return {};
    return module.names.intern(std::string(ctx.idents().text(ident)).append(suffix));
  }

  const CompileContext &ctx;
  ssa::Module &module;
  // The symbol of each function, by entity. lower_to_ssa fills it before lowering the first body.
  std::unordered_map<EntityID, bts::StringID, pepp::handle_hash<EntityID>> symbols;
};

} // namespace pepp::tc::c
