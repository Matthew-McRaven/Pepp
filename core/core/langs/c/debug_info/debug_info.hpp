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
#include "core/compile/source/debug_location.hpp"
#include "core/formats/dwarf/die_tree.hpp"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/debug_info/types.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/stack_slot.hpp"

namespace pepp::tc::c {

// The debugging information entries of one compilation unit. Callers must pass the IL name of each symbol.
class DebugInfo {
public:
  explicit DebugInfo(CompileContext &ctx);
  DebugInfo(const DebugInfo &) = delete;
  DebugInfo &operator=(const DebugInfo &) = delete;

  const bts::DebugInfoTree &tree() const noexcept { return _tree; }

  void append_function(const Declaration &declaration, std::string_view symbol);
  void append_global_variable(const Declaration &declaration, std::string_view symbol);
  // The members up to append_slot_locations() apply to the function last passed to append_function().
  void append_static_local(const Declaration &declaration, std::string_view symbol);
  void append_local(const Declaration &declaration);
  // Appends a block that holds the locals passed until the matching end_lexical_block().
  void begin_lexical_block();
  void end_lexical_block();
  // Returns the innermost open lexical block, or the function if none is open.
  support::DebugScopeID current_scope() const { return support::DebugScopeID{_scope_entry.value}; }
  // Gives a location to each parameter and local having a slot. Callers must append the locals first.
  void append_slot_locations(const std::unordered_map<EntityID, StackSlot, bts::handle_hash<EntityID>> &object_slots);
  // Appends a non-defining entry for an entity without one. Callers must append every definition first.
  void append_declaration(const Declaration &declaration);

private:
  // Also maps the entity to the entry, for append_declaration() and append_slot_locations().
  bts::DebugInfoTreeID create_entry(bts::DebugInfoTreeID parent, bts::Tags tag, const Declaration &declaration);
  void append_variable(bts::DebugInfoTreeID parent, const Declaration &declaration, std::string_view symbol);

  CompileContext &_ctx;
  bts::DebugInfoTree _tree;
  TypeEntries _types;
  std::string _function_symbol;
  bts::DebugInfoTreeID _scope_entry;
  std::unordered_map<EntityID, bts::DebugInfoTreeID, bts::handle_hash<EntityID>> _entity_entries;
};

} // namespace pepp::tc::c
