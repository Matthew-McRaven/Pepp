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
#include <stdexcept>
#include <string_view>
#include <vector>
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/rnglists.hpp"
#include "core/formats/dwarf/sections.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug/line.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc {
struct InlineMacroDefinition;
}

namespace pepp::core::symbol {
class SymbolTable;
}

namespace pepp::tc::asmb {
static inline const auto debugProducer = "Pepp";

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
std::vector<DefinedSymbol> defined_symbols(const std::vector<Section> &prog, DebugFileTable &file_table);
// Returns all undefined symbols of a table.
std::vector<std::string_view> undefined_symbols(const pepp::core::symbol::SymbolTable &table);

// Write the attributes shared by every compilation unit.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void describe_unit(const pepp::bts::DwarfOutput<B, E> &out, pepp::bts::DebugInfoEntryWriter<E> &unit,
                   std::string_view name) {
  unit.value({.string = name});
  unit.value({.string = out.directory});
  unit.value({.string = debugProducer});
  unit.value({.number = bits::to_underlying(pepp::bts::Languages::DW_LANG_Assembler)});
}

// Write a child of unit for symbol. Relocate the address of a function, label or variable against its section.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_symbol_entry(pepp::bts::DwarfOutput<B, E> &out, pepp::bts::DebugInfoEntryWriter<E> &unit,
                        const DefinedSymbol &symbol) {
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
size_t write_range_list(pepp::bts::DwarfOutput<B, E> &out, const std::vector<Section> &prog) {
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
void write_source_unit(pepp::bts::DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name,
                       size_t line_offset, size_t range_list, size_t macro_offset,
                       bits::span<const detail::DefinedSymbol> symbols,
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
void write_line_tables_only_unit(pepp::bts::DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name,
                                 size_t line_offset) {
  pepp::bts::CompileUnitWriter<E> unit(out.info.data, detail::unit_abbreviations[1], out.address_size,
                                       static_cast<u32>(abbrev_offset));
  auto &relocations = out.info.relocations;
  relocations.push_back({unit.abbrev_offset_field(), out.abbrev.index, abbrev_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = line_offset}), out.line.index, line_offset, out.offset_relocation});
  detail::describe_unit(out, unit, name);
}

// Returns the source's line table in section offsets. If debug info is on, also fills the DWARF sections.
std::vector<pepp::bts::LineRow> write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size,
                                                 u32 address_relocation, u32 offset_relocation,
                                                 const std::vector<Section> &prog, const AddressTable &addrs,
                                                 const pepp::core::symbol::SymbolTable &table,
                                                 bits::span<const Listing> listings, const DebugLineFiles &files = {},
                                                 const std::vector<const InlineMacroDefinition *> &macros = {});

} // namespace pepp::tc::asmb
