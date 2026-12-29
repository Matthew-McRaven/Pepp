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
#include "core/langs/asmb/debug_info.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/context.hpp"

namespace {
// The source compilation unit's attributes, from Section 3.1.1. The order matches that of GNU as, with the addition of
// DW_AT_macros.
constexpr auto unit_attributes = std::to_array<pepp::bts::AttributeSpecification>({
    {pepp::bts::AttributeNames::DW_AT_stmt_list, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_ranges, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_macros, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_name, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_comp_dir, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_producer, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_language, pepp::bts::AttributeForms::DW_FORM_data2},
});
// A listing compilation unit lacks DW_AT_ranges, causing address lookups to resolve to the source unit.
constexpr auto listing_unit_attributes = std::to_array<pepp::bts::AttributeSpecification>({
    {pepp::bts::AttributeNames::DW_AT_stmt_list, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_name, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_comp_dir, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_producer, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_language, pepp::bts::AttributeForms::DW_FORM_data2},
});
// Returns the attributes shared by all symbol entries. The value attribute and its form vary by tag.
std::vector<pepp::bts::AttributeSpecification> symbol_attributes(pepp::bts::AttributeNames value,
                                                                 pepp::bts::AttributeForms form) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  return {{DW_AT_name, DW_FORM_string},
          {DW_AT_decl_file, DW_FORM_udata},
          {DW_AT_decl_line, DW_FORM_udata},
          {value, form},
          {DW_AT_external, DW_FORM_flag}};
}
// Returns the attributes of an assembly function's entry.
std::vector<pepp::bts::AttributeSpecification> function_attributes() {
  auto ret = symbol_attributes(pepp::bts::AttributeNames::DW_AT_low_pc, pepp::bts::AttributeForms::DW_FORM_addr);
  ret.push_back({pepp::bts::AttributeNames::DW_AT_high_pc, pepp::bts::AttributeForms::DW_FORM_udata});
  return ret;
}
const auto abbreviations = std::to_array<pepp::bts::Abbreviation>({
    {1, pepp::bts::Tags::DW_TAG_compile_unit, pepp::bts::ChildrenDetermination::DW_CHILDREN_yes,
     {unit_attributes.begin(), unit_attributes.end()}},
    {2, pepp::bts::Tags::DW_TAG_compile_unit, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     {listing_unit_attributes.begin(), listing_unit_attributes.end()}},
    // Section 3.6.
    {3, pepp::bts::Tags::DW_TAG_label, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     symbol_attributes(pepp::bts::AttributeNames::DW_AT_low_pc, pepp::bts::AttributeForms::DW_FORM_addr)},
    // Section 4.1 item 4.
    {4, pepp::bts::Tags::DW_TAG_variable, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     symbol_attributes(pepp::bts::AttributeNames::DW_AT_location, pepp::bts::AttributeForms::DW_FORM_exprloc)},
    // Section 4.1 item 10. Section 7.5.5 recommends DW_FORM_udata over DW_FORM_data<n> for integers.
    {5, pepp::bts::Tags::DW_TAG_constant, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     symbol_attributes(pepp::bts::AttributeNames::DW_AT_const_value, pepp::bts::AttributeForms::DW_FORM_udata)},
    // Section 4.1 item 3. A global definition with DW_AT_external in this or another unit supplies the value.
    {6, pepp::bts::Tags::DW_TAG_variable, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     {{pepp::bts::AttributeNames::DW_AT_name, pepp::bts::AttributeForms::DW_FORM_string},
      {pepp::bts::AttributeNames::DW_AT_external, pepp::bts::AttributeForms::DW_FORM_flag_present},
      {pepp::bts::AttributeNames::DW_AT_declaration, pepp::bts::AttributeForms::DW_FORM_flag_present}}},
    // Sections 3.3.1 and 3.3.3.
    {7, pepp::bts::Tags::DW_TAG_subprogram, pepp::bts::ChildrenDetermination::DW_CHILDREN_no, function_attributes()},
});
} // namespace

const bits::span<const pepp::bts::Abbreviation> pepp::tc::asmb::detail::unit_abbreviations = abbreviations;

std::vector<pepp::tc::asmb::detail::DefinedSymbol>
pepp::tc::asmb::detail::defined_symbols(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                                        DebugFileTable &file_table) {
  using pepp::core::symbol::Binding;
  using pepp::core::symbol::Type;
  using enum pepp::bts::Tags;
  std::vector<std::pair<const pepp::core::symbol::Entry *, support::SourceLocation>> declared;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      const auto *declaration = line->typed_attribute<SymbolDeclaration>();
      if (!declaration || !declaration->entry || !declaration->entry->value) continue;
      const auto &entry = *declaration->entry;
      const auto type = entry.value->type();
      if (entry.is_undefined() || is_local_label(entry) || type == Type::Deleted || type == Type::Empty) continue;
      declared.emplace_back(&entry, line->location);
    }
  }
  std::ranges::stable_sort(declared, {}, [](const auto &symbol) { return symbol.second.physical_line(); });
  // A label on a macro invocation is declared twice, by the invocation and by the first SymbolLine of its expansion.
  std::set<const pepp::core::symbol::Entry *> seen;
  std::vector<DefinedSymbol> ret;
  for (const auto &[entry, location] : declared) {
    if (!seen.insert(entry).second) continue;
    const auto [file, line] = file_table.coordinates(location);
    const auto type = entry->value->type();
    const u64 size = entry->size.value_or(0);
    ret.push_back({.name = entry->name,
                   .tag = type == Type::Constant ? DW_TAG_constant
                          : type != Type::Code   ? DW_TAG_variable
                          : size != 0            ? DW_TAG_subprogram
                                                 : DW_TAG_label,
                   .file = file,
                   .line = line,
                   .value = entry->value->value()(),
                   .size = size,
                   .section = entry->section_index,
                   .external = entry->binding != Binding::Local});
  }
  return ret;
}

std::vector<std::string_view> pepp::tc::asmb::detail::undefined_symbols(const pepp::core::symbol::LeafTable &table) {
  std::vector<std::shared_ptr<pepp::core::symbol::Entry>> entries;
  pepp::core::symbol::enumerate(table, entries);
  std::vector<std::string_view> ret;
  for (const auto &entry : entries)
    if (entry->is_undefined()) ret.push_back(entry->name);
  std::ranges::sort(ret);
  return ret;
}
