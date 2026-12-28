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
#include <unordered_set>
#include "core/formats/dwarf/die_tree.hpp"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/debug_info/types.hpp"
#include "core/langs/c/entity_id.hpp"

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
  // Callers must first call append_function() for the enclosing function.
  void append_static_local(const Declaration &declaration, std::string_view symbol);
  // Appends a non-defining entry for an entity without one. Callers must append every definition first.
  void append_declaration(const Declaration &declaration);

private:
  // Also records the entity, so that append_declaration() skips it.
  bts::DebugInfoTreeID create_entry(bts::DebugInfoTreeID parent, bts::Tags tag, const Declaration &declaration);
  void append_coordinates(bts::DebugInfoTreeID entry, SourceSite site);
  void append_variable(bts::DebugInfoTreeID parent, const Declaration &declaration, std::string_view symbol);

  CompileContext &_ctx;
  bts::DebugInfoTree _tree;
  TypeEntries _types;
  bts::DebugInfoTreeID _function_entry;
  std::unordered_set<EntityID, bts::handle_hash<EntityID>> _described_entities;
};

} // namespace pepp::tc::c
