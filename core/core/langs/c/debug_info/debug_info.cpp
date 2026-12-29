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

#include "core/langs/c/debug_info/debug_info.hpp"
#include <string>
#include <utility>
#include <variant>

namespace pepp::tc::c {

using bts::DebugInfoTreeID;
using enum bts::Tags;
using enum bts::AttributeNames;
using enum bts::AttributeForms;

DebugInfo::DebugInfo(CompileContext &ctx) : _ctx(ctx), _types(ctx, _tree) {
  // The newest C code of DWARF 5 Table 7.17. GCC also writes it for C17 and C23.
  const u64 language = std::to_underlying(bts::Languages::DW_LANG_C11);
  _tree.append_attribute(_tree.root(), DW_AT_language, DW_FORM_data2, language);
}

void DebugInfo::append_function(const Declaration &declaration, std::string_view symbol) {
  _function_symbol = symbol;
  const TypeRef desugared = _ctx.types().desugared_type(declaration.type_as_written).type;
  const auto &type = *std::get<const FunctionType *>(desugared);
  const auto function = create_entry(_tree.root(), DW_TAG_subprogram, declaration);
  _scope_entry = function;
  _types.append_function_type(function, type);
  _tree.append_attribute(function, DW_AT_low_pc, DW_FORM_addr, bts::SymbolAddress{_function_symbol});
  // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (DWARF 5 2.17.2).
  _tree.append_attribute(function, DW_AT_high_pc, DW_FORM_data4, bts::SymbolSize{_function_symbol});
  // DWARF 5 3.3.5.
  _tree.append_attribute(function, DW_AT_frame_base, DW_FORM_exprloc, bts::FrameBase{_function_symbol});
  // DWARF 5 3.3.4.
  for (const Parameter &parameter : declaration.parameters) {
    const auto entry = _tree.append_child(function, DW_TAG_formal_parameter);
    _types.append_name(entry, parameter.name);
    _types.append_coordinates(entry, parameter.site);
    _types.append_type(entry, parameter.type_as_written);
    if (parameter.entity) _entity_entries.emplace(parameter.entity, entry);
  }
  if (type.prototype == Prototype::Variadic) _tree.append_child(function, DW_TAG_unspecified_parameters);
}

void DebugInfo::append_global_variable(const Declaration &declaration, std::string_view symbol) {
  append_variable(_tree.root(), declaration, symbol);
}

void DebugInfo::append_static_local(const Declaration &declaration, std::string_view symbol) {
  append_variable(_scope_entry, declaration, symbol);
}

// DWARF 5 3.3.4.
void DebugInfo::append_local(const Declaration &declaration) {
  _types.append_type(create_entry(_scope_entry, DW_TAG_variable, declaration), declaration.type_as_written);
}

// DWARF 5 3.5.
void DebugInfo::begin_lexical_block() { _scope_entry = _tree.append_child(_scope_entry, DW_TAG_lexical_block); }

void DebugInfo::end_lexical_block() { _scope_entry = _tree[_scope_entry].parent; }

// DWARF 5 4.1 item 4.
void DebugInfo::append_slot_locations(const std::unordered_map<EntityID, tac::Ref, bts::handle_hash<EntityID>> &slots) {
  for (const auto &[entity, slot] : slots)
    // A compound literal has a slot but no entry.
    if (const auto entry = _entity_entries.find(entity); entry != _entity_entries.end())
      _tree.append_attribute(entry->second, DW_AT_location, DW_FORM_exprloc,
                             bts::FrameObject{_function_symbol, slot.index});
}

void DebugInfo::append_declaration(const Declaration &declaration) {
  if (_entity_entries.contains(declaration.entity)) return;
  const auto type = _ctx.types().desugared_type(declaration.type_as_written).type;
  const auto *function = std::get_if<const FunctionType *>(&type);
  const auto entry = create_entry(_tree.root(), function ? DW_TAG_subprogram : DW_TAG_variable, declaration);
  if (function) _types.append_function_type(entry, **function);
  else _types.append_type(entry, declaration.type_as_written);
  // DWARF 5 2.13.1.
  _tree.append_flag(entry, DW_AT_declaration);
}

DebugInfoTreeID DebugInfo::create_entry(DebugInfoTreeID parent, bts::Tags tag, const Declaration &declaration) {
  const auto ret = _tree.append_child(parent, tag);
  _entity_entries.emplace(declaration.entity, ret);
  _types.append_name(ret, declaration.name);
  _types.append_coordinates(ret, declaration.name_site);
  // DWARF 5 3.3.1, and 4.1 item 2.
  if (declaration.linkage == Linkage::External) _tree.append_flag(ret, DW_AT_external);
  return ret;
}

void DebugInfo::append_variable(DebugInfoTreeID parent, const Declaration &declaration, std::string_view symbol) {
  const auto entry = create_entry(parent, DW_TAG_variable, declaration);
  _types.append_type(entry, declaration.type_as_written);
  // Omit a thread-local object's location, since DW_OP_addr gives one address for all threads.
  if (declaration.duration != StorageDuration::Thread)
    _tree.append_attribute(entry, DW_AT_location, DW_FORM_exprloc, bts::SymbolAddress{std::string{symbol}});
}

} // namespace pepp::tc::c
