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
  const auto &type = *std::get<const FunctionType *>(declaration.type.type);
  _function_entry = create_entry(_tree.root(), DW_TAG_subprogram, declaration);
  _types.append_function_type(_function_entry, type);
  _tree.append_attribute(_function_entry, DW_AT_low_pc, DW_FORM_addr, bts::SymbolAddress{std::string{symbol}});
  // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (DWARF 5 2.17.2).
  _tree.append_attribute(_function_entry, DW_AT_high_pc, DW_FORM_data4, bts::SymbolSize{std::string{symbol}});
  // DWARF 5 3.3.4.
  for (const Parameter &parameter : declaration.parameters) {
    const auto entry = _tree.append_child(_function_entry, DW_TAG_formal_parameter);
    _types.append_name(entry, parameter.name);
    append_coordinates(entry, parameter.site);
    _types.append_type(entry, parameter.type);
  }
  if (type.prototype == Prototype::Variadic) _tree.append_child(_function_entry, DW_TAG_unspecified_parameters);
}

void DebugInfo::append_global_variable(const Declaration &declaration, std::string_view symbol) {
  append_variable(_tree.root(), declaration, symbol);
}

void DebugInfo::append_static_local(const Declaration &declaration, std::string_view symbol) {
  append_variable(_function_entry, declaration, symbol);
}

void DebugInfo::append_declaration(const Declaration &declaration) {
  if (_described_entities.contains(declaration.entity)) return;
  const auto *function = std::get_if<const FunctionType *>(&declaration.type.type);
  const auto entry = create_entry(_tree.root(), function ? DW_TAG_subprogram : DW_TAG_variable, declaration);
  if (function) _types.append_function_type(entry, **function);
  else _types.append_type(entry, declaration.type);
  // DWARF 5 2.13.1.
  _tree.append_flag(entry, DW_AT_declaration);
}

DebugInfoTreeID DebugInfo::create_entry(DebugInfoTreeID parent, bts::Tags tag, const Declaration &declaration) {
  _described_entities.insert(declaration.entity);
  const auto ret = _tree.append_child(parent, tag);
  _types.append_name(ret, declaration.name);
  append_coordinates(ret, declaration.name_site);
  // DWARF 5 3.3.1, and 4.1 item 2.
  if (declaration.linkage == Linkage::External) _tree.append_flag(ret, DW_AT_external);
  return ret;
}

// DWARF 5 2.14.
void DebugInfo::append_coordinates(DebugInfoTreeID entry, SourceSite site) {
  const auto &sources = _ctx.locations();
  const auto [file, line] = sources.presumed_location(sources.expansion_location(site));
  if (!file || line == 0) return;
  _tree.append_attribute(entry, DW_AT_decl_file, DW_FORM_udata, bts::SourceFile{file.value});
  _tree.append_attribute(entry, DW_AT_decl_line, DW_FORM_udata, u64{line});
}

void DebugInfo::append_variable(DebugInfoTreeID parent, const Declaration &declaration, std::string_view symbol) {
  const auto entry = create_entry(parent, DW_TAG_variable, declaration);
  _types.append_type(entry, declaration.type);
  // Omit a thread-local object's location, since DW_OP_addr gives one address for all threads.
  if (declaration.duration != StorageDuration::Thread)
    _tree.append_attribute(entry, DW_AT_location, DW_FORM_exprloc, bts::SymbolAddress{std::string{symbol}});
}

} // namespace pepp::tc::c
