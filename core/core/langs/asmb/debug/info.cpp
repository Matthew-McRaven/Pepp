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
#include "core/langs/asmb/debug/info.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/dwarf/die_tree_output.hpp"
#include "core/langs/asmb/debug/frame.hpp"
#include "core/langs/asmb/debug/info_tree.hpp"
#include "core/langs/asmb/debug/macro.hpp"
#include "core/langs/asmb/debug/sized_function.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"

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

// Returns the tag (Sections 3.3, 3.6 and 4.1). A label declared @notype is code if its line is an instruction.
pepp::bts::Tags tag_of(const pepp::core::symbol::Entry &entry) {
  using enum pepp::bts::Tags;
  using enum pepp::bts::SymbolType;
  if (entry.is_constant()) return DW_TAG_constant;
  const auto type = pepp::tc::asmb::elf_type_of(entry);
  const auto *location = location_of(entry);
  const bool is_code = type == STT_FUNC || (type == STT_NOTYPE && location && location->is_code);
  if (!is_code) return DW_TAG_variable;
  return pepp::tc::asmb::elf_size_of(entry) != 0 ? DW_TAG_subprogram : DW_TAG_label;
}
} // namespace

const bits::span<const pepp::bts::Abbreviation> pepp::tc::asmb::detail::unit_abbreviations = abbreviations;

std::vector<pepp::tc::asmb::detail::DefinedSymbol>
pepp::tc::asmb::detail::defined_symbols(const std::vector<Section> &prog, DebugFileTable &file_table) {
  using pepp::core::symbol::Binding;
  std::vector<std::pair<const pepp::core::symbol::Entry *, support::SourceLocation>> declared;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      const auto *declaration = line->typed_attribute<SymbolDeclaration>();
      if (!declaration || !declaration->entry) continue;
      const auto &entry = *declaration->entry;
      if (is_local_label(entry) || (!entry.is_constant() && !location_of(entry))) continue;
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
    ret.push_back({.name = entry->name,
                   .tag = tag_of(*entry),
                   .file = file,
                   .line = line,
                   .value = numeric_value(*entry),
                   .size = elf_size_of(*entry),
                   .section = elf_section_of(*entry),
                   .external = entry->binding != Binding::Local});
  }
  return ret;
}

std::vector<std::string_view> pepp::tc::asmb::detail::undefined_symbols(const pepp::core::symbol::SymbolTable &table) {
  std::vector<pepp::core::symbol::Entry *> entries;
  pepp::core::symbol::enumerate(table, entries);
  std::vector<std::string_view> ret;
  for (const auto &entry : entries)
    if (entry->is_undefined()) ret.push_back(entry->name);
  std::ranges::sort(ret);
  return ret;
}

std::vector<pepp::bts::LineRow>
pepp::tc::asmb::write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size, u32 address_relocation,
                                 u32 offset_relocation, const std::vector<Section> &prog, const AddressTable &addrs,
                                 const pepp::core::symbol::SymbolTable &table, bits::span<const Listing> listings,
                                 const DebugLineFiles &files,
                                 const std::vector<const InlineMacroDefinition *> &macros) {
  const auto source_name = source_unit_name(files);
  const auto directory = detail::name_or(files.directory, ".");
  // Map every row, symbol, entry and macro before writing the source's line program, whose header lists the files.
  DebugFileTable file_table(files);
  auto rows = detail::source_line_rows(prog, addrs, files, file_table);
  if (!files.debug_info) return rows;
  const auto assembly_rows = detail::assembly_line_rows(prog, addrs, files, rows);
  std::vector<detail::SizedFunction> functions;
  if (files.context) functions = detail::sized_functions(files.context->lines(), addrs);
  std::optional<pepp::bts::DebugInfoTree> compiled_tree;
  std::vector<detail::DefinedSymbol> symbols;
  if (!files.entries) symbols = detail::defined_symbols(prog, file_table);
  else compiled_tree = detail::resolve_values(*files.entries, table, functions, file_table);
  for (const auto *macro : macros) file_table.coordinates(macro->location);
  auto f = [&](auto &file) {
    if (!file) return;
    pepp::bts::DwarfOutput out(*file, address_size, address_relocation, offset_relocation, directory);
    const auto line_program = write_line_program(out, source_name, file_table.names().subspan(1), rows);
    const auto range_list = write_range_list(out, prog);
    const auto abbrev_offset = pepp::bts::write_abbreviations(out.abbrev.data, detail::unit_abbreviations);
    if (compiled_tree) {
      using enum pepp::bts::AttributeNames;
      using enum pepp::bts::AttributeForms;
      const auto root = compiled_tree->root();
      // Compilation unit attributes (Section 3.1.1).
      compiled_tree->append_attribute(root, DW_AT_stmt_list, DW_FORM_sec_offset,
                                      pepp::bts::SectionOffset{out.line.name, line_program});
      compiled_tree->append_attribute(root, DW_AT_ranges, DW_FORM_sec_offset,
                                      pepp::bts::SectionOffset{out.rnglists.name, range_list});
      compiled_tree->append_attribute(root, DW_AT_name, DW_FORM_string, std::string(source_name));
      compiled_tree->append_attribute(root, DW_AT_comp_dir, DW_FORM_string, std::string(out.directory));
      compiled_tree->append_attribute(root, DW_AT_producer, DW_FORM_string, std::string(debugProducer));
      pepp::bts::write_compile_unit(out, std::move(*compiled_tree));
    } else {
      const auto macro_offset = write_macro_unit(out, line_program, file_table, macros);
      const auto declarations = detail::undefined_symbols(table);
      write_source_unit(out, abbrev_offset, source_name, line_program, range_list, macro_offset, symbols, declarations);
    }
    const auto write_lines = [&](std::string_view name, bits::span<const pepp::bts::LineRow> line_table) {
      write_line_tables_only_unit(out, abbrev_offset, name, write_line_program(out, name, {}, line_table));
    };
    // Must follow the source's unit, since LLDB and addr2line report the first unit covering an address.
    if (!assembly_rows.empty()) write_lines(assembly_file(files), assembly_rows);
    for (const auto &listing : listings) write_lines(listing.file, listing.rows);
    if (files.cie) write_call_frames(out, *files.cie, functions, addrs);
    out.relocate();
  };
  std::visit(f, elf);
  return rows;
}
