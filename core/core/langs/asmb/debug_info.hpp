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
#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/rnglists.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug_frame.hpp"
#include "core/langs/asmb/debug_info_tree.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/langs/asmb/debug_sections.hpp"
#include "core/langs/asmb/sized_function.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::core::symbol {
class SymbolTable;
}

namespace pepp::tc::asmb {
namespace detail {
// The source unit, line-tables-only unit, label, variable, constant, declaration and function abbreviations, in that
// order. The variable must precede the declaration, since write_symbol_entry selects the first abbreviation with a
// symbol's tag.
extern const bits::span<const pepp::bts::Abbreviation> unit_abbreviations;

// A symbol defined by a source line.
struct DefinedSymbol {
  // Points into the symbol table.
  std::string_view name;
  // DW_TAG_subprogram, DW_TAG_label, DW_TAG_variable, or DW_TAG_constant.
  pepp::bts::Tags tag;
  // The declaration coordinates of the defining line.
  u32 file, line;
  // The offset of a function, label or variable within its section, or the value of a constant.
  u64 value;
  // The st_size of the symbol.
  u64 size;
  u16 section;
  bool external;
};
// Returns the defined symbols of prog, ordered by physical line. Omits local ".L" symbols.
std::vector<DefinedSymbol>
defined_symbols(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                DebugFileTable &file_table);
// Returns all undefined symbols of a table.
std::vector<std::string_view> undefined_symbols(const pepp::core::symbol::SymbolTable &table);

// Write the attributes shared by every compilation unit.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void describe_unit(const DwarfOutput<B, E> &out, pepp::bts::DebugInfoEntryWriter<E> &unit, std::string_view name) {
  unit.value({.string = name});
  unit.value({.string = out.directory});
  unit.value({.string = debugProducer});
  unit.value({.number = bits::to_underlying(pepp::bts::Languages::DW_LANG_Assembler)});
}

// Write a child of unit for symbol. Relocate the address of a function, label or variable against its section.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_symbol_entry(DwarfOutput<B, E> &out, pepp::bts::DebugInfoEntryWriter<E> &unit, const DefinedSymbol &symbol) {
  using enum pepp::bts::Tags;
  const auto abbreviation = std::ranges::find(unit_abbreviations, symbol.tag, &pepp::bts::Abbreviation::tag);
  if (abbreviation == unit_abbreviations.end()) throw std::logic_error("no abbreviation for the symbol's tag");
  auto child = unit.child(*abbreviation);
  child.value({.string = symbol.name});
  // Section 2.14 reserves 0 for no file. debug_line_header copies the source into entry 1.
  // symbols are always against the CU's primary file (for now), which is both 0 and 1.
  child.value({.number = symbol.file});
  child.value({.number = symbol.line});
  const auto relocate = [&](size_t offset) {
    out.info.relocations.push_back({offset, symbol.section, symbol.value, out.address_relocation});
  };
  if (symbol.tag == DW_TAG_constant) child.value({.number = symbol.value});
  else if (symbol.tag == DW_TAG_label || symbol.tag == DW_TAG_subprogram)
    relocate(child.value({.number = symbol.value}));
  else relocate(child.address_location(symbol.value));
  child.value({.number = symbol.external});
  // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (Section 2.17.2).
  if (symbol.tag == DW_TAG_subprogram) child.value({.number = symbol.size});
}
} // namespace detail

// Write a range list into .debug_rnglists with one range per section in prog, and return the list's offset.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
size_t write_range_list(DwarfOutput<B, E> &out,
                        const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog) {
  pepp::bts::RangeListWriter<E> ranges(out.rnglists.data, out.address_size);
  const auto list = ranges.list_offset();
  for (const auto &[desc, lines] : prog) {
    // NOBITS has no data, so its extent comes from its addresses.
    const u64 size = desc.flags.z ? desc.byte_count : out.file.section_data[desc.section_index]->size();
    if (size == 0) continue;
    out.rnglists.relocations.push_back({ranges.start_length(0, size), desc.section_index, 0, out.address_relocation});
  }
  ranges.end_list();
  ranges.finish();
  return list;
}

// Write the source's compilation unit. abbrev_offset, line_offset, range_list, and macro_offset are offsets into
// .debug_abbrev, .debug_line, .debug_rnglists, and .debug_macro. Write symbols, then a declaration for each name in
// declarations, as children of the unit.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_source_unit(DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name, size_t line_offset,
                       size_t range_list, size_t macro_offset, bits::span<const detail::DefinedSymbol> symbols,
                       bits::span<const std::string_view> declarations) {
  pepp::bts::CompileUnitWriter<E> unit(out.info.data, detail::unit_abbreviations[0], out.address_size,
                                       static_cast<u32>(abbrev_offset));
  auto &relocations = out.info.relocations;
  relocations.push_back({unit.abbrev_offset_field(), out.abbrev.index, abbrev_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = line_offset}), out.line.index, line_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = range_list}), out.rnglists.index, range_list, out.offset_relocation});
  relocations.push_back({unit.value({.number = macro_offset}), out.macro.index, macro_offset, out.offset_relocation});
  detail::describe_unit(out, unit, name);
  for (const auto &symbol : symbols) detail::write_symbol_entry(out, unit, symbol);
  // Write only the name, since DW_FORM_flag_present encodes no value.
  for (const auto declaration : declarations) unit.child(detail::unit_abbreviations[5]).value({.string = declaration});
}

// Write a compilation unit with a line table but no DW_AT_ranges or DW_AT_macros.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_line_tables_only_unit(DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name,
                                 size_t line_offset) {
  pepp::bts::CompileUnitWriter<E> unit(out.info.data, detail::unit_abbreviations[1], out.address_size,
                                       static_cast<u32>(abbrev_offset));
  auto &relocations = out.info.relocations;
  relocations.push_back({unit.abbrev_offset_field(), out.abbrev.index, abbrev_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = line_offset}), out.line.index, line_offset, out.offset_relocation});
  detail::describe_unit(out, unit, name);
}

// Returns the source's line table in section offsets. If debug info is on, also fills the DWARF sections.
template <typename Address>
std::vector<pepp::bts::LineRow>
write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size, u32 address_relocation, u32 offset_relocation,
                 const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                 const IRMemoryAddressTable<Address> &addrs, const pepp::core::symbol::SymbolTable &table,
                 bits::span<const Listing> listings, const DebugLineFiles &files = {},
                 const std::vector<const InlineMacroDefinition *> &macros = {}) {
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
    DwarfOutput out(*file, address_size, address_relocation, offset_relocation, directory);
    const auto line_program = write_line_program(out, source_name, file_table.names().subspan(1), rows);
    const auto range_list = write_range_list(out, prog);
    const auto abbrev_offset = pepp::bts::write_abbreviations(out.abbrev.data, detail::unit_abbreviations);
    if (compiled_tree) write_tree_unit(out, std::move(*compiled_tree), source_name, line_program, range_list, table);
    else {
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

} // namespace pepp::tc::asmb
