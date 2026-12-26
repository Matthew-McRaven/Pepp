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

#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/module.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/context.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

struct Declaration;

// Returns the base, or the base followed by a period and the lowest free number. The predicate returns true for a taken
// name.
template <typename IsTaken>
bts::StringID unique_symbol(ssa::Module &module, const std::string &base, IsTaken is_taken) {
  bts::StringID name = module.names.intern(base);
  for (u32 suffix = 1; is_taken(name); ++suffix) name = module.names.intern(base + "." + std::to_string(suffix));
  return name;
}

// A function defined or used in the unit.
struct UsedFunction {
  bts::StringID symbol;
  // The type at the first use.
  const FunctionType *type;
};

// Lowering a Module creates one ModuleState, and one FunctionState per function.
struct ModuleState {
  ModuleState(const CompileContext &ctx, ssa::Module &module) : ctx(ctx), module(module) {}

  // Interns the identifier's text plus a suffix in the module. Returns the zero ID if the identifier is absent.
  bts::StringID intern_name(IdentID ident, std::string_view suffix = {}) {
    if (!ident) return {};
    return module.names.intern(std::string(ctx.idents().text(ident)).append(suffix));
  }

  // Returns the symbol of an entity and whether this call interned it. Needed because a function or object may be used
  // before it is defined, and a block-scope declaration may be its only declaration.
  std::pair<bts::StringID, bool> get_or_create_symbol(EntityID entity, IdentID name) {
    const auto [entry, inserted] = symbols.try_emplace(entity);
    if (inserted) entry->second = intern_name(name);
    return {entry->second, inserted};
  }

  // Returns the symbol of a function. Records the function at its first use, so lowering can declare it.
  bts::StringID get_or_create_function_symbol(EntityID entity, IdentID name, const FunctionType &type) {
    const auto [symbol, inserted] = get_or_create_symbol(entity, name);
    if (inserted) used_functions.push_back({symbol, &type});
    return symbol;
  }

  // Returns the symbol of an object. Unlike a function, it is not recorded for declaration.
  bts::StringID get_or_create_object_symbol(EntityID entity, IdentID name) {
    return get_or_create_symbol(entity, name).first;
  }

  // Returns the linkage of a file-scope entity's definition, ignoring 'inline'. The entity's first file-scope
  // declaration decides the linkage: internal if that declaration has 'static' (C23 6.2.2p3), otherwise external (C23
  // 6.2.2p4 and p5). A later declaration with the other linkage makes the behavior undefined (C23 6.2.2p7). Does not
  // detect 'constexpr' (C23 6.2.2p3), since the parser records no such storage class. Throws std::logic_error if no
  // declaration of the entity was recorded.
  ssa::Linkage definition_linkage(EntityID entity) const;

  const CompileContext &ctx;
  ssa::Module &module;
  std::unordered_map<EntityID, bts::StringID, pepp::handle_hash<EntityID>> symbols;
  // Maps the interned bytes and alignment of a string literal to the symbol of its data object. The alignment is part
  // of the key because equal bytes can come from different code unit types.
  std::map<std::pair<bts::StringID, u32>, bts::StringID> string_symbols;
  // Maps each RecordType to its IL type, so two definitions with one tag get separate types.
  std::unordered_map<const RecordType *, ssa::TypeID> record_types;
  // The first declaration of each file-scope entity. An initializer refers only to an earlier entity, so the base of an
  // address constant is found here. Also decides whether the entity's definition is internal.
  std::unordered_map<EntityID, const Declaration *, pepp::handle_hash<EntityID>> declarations;
  // In order of first use.
  std::vector<UsedFunction> used_functions;
};

} // namespace pepp::tc::c
