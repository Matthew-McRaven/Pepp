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
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/module.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

class DebugInfo;

// Returns the IL linkage of a file-scope definition. Callers must give an inline definition AvailableExternally.
inline tac::Linkage definition_linkage(const Declaration &declaration) {
  return declaration.linkage == Linkage::Internal ? tac::Linkage::Internal : tac::Linkage::External;
}

// A function defined or used in the unit.
struct UsedFunction {
  bts::StringID symbol;
  // The type at the first use.
  const FunctionType *type;
};

// Lowering a Module creates one ModuleState, and one FunctionState per function.
struct ModuleState {
  ModuleState(CompileContext &ctx, tac::Module &module, DebugInfo *debug_info = nullptr)
      : ctx(ctx), module(module), debug_info(debug_info) {}

  // Interns the identifier's text plus a suffix in the module. Returns the zero ID if the identifier is absent.
  bts::StringID intern_name(IdentID ident, std::string_view suffix = {}) {
    if (!ident) return {};
    return module.names.intern(std::string(ctx.idents().text(ident)).append(suffix));
  }

  // Returns a new symbol on each call (e.g., .str, .str.1). The base must contain a period, which no C identifier has.
  bts::StringID unique_symbol(const std::string &base) {
    const bts::StringID symbol = module.names.intern(base);
    const u32 count = symbol_counts[symbol]++;
    return count == 0 ? symbol : module.names.intern(base + "." + std::to_string(count));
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

  CompileContext &ctx;
  tac::Module &module;
  // If null, lowering describes no functions or objects.
  DebugInfo *debug_info;
  std::unordered_map<EntityID, bts::StringID, bts::handle_hash<EntityID>> symbols;
  // The number of calls to unique_symbol() for each base.
  std::unordered_map<bts::StringID, u32, bts::handle_hash<bts::StringID>> symbol_counts;
  // Maps the interned bytes and alignment of a string literal to the symbol of its data object. The alignment is part
  // of the key because equal bytes can come from different code unit types.
  std::map<std::pair<bts::StringID, u32>, bts::StringID> string_symbols;
  // Maps each RecordType to its IL type, so two definitions with one tag get separate types.
  std::unordered_map<const RecordType *, tac::TypeID> record_types;
  // The first declaration of each file-scope entity, for looking up the base of an address constant.
  std::unordered_map<EntityID, const Declaration *, bts::handle_hash<EntityID>> declarations;
  // In order of first use.
  std::vector<UsedFunction> used_functions;
  // The symbols of the non-returning functions used so far.
  std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> noreturn_functions;
};

} // namespace pepp::tc::c
