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
#include <array>
#include <memory>
#include <optional>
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
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/langs/asmb/debug_sections.hpp"

namespace pepp::tc {
namespace detail {
// The source compile unit's attributes, from Section 3.1.1. The order matches that of GNU as, with the addition of
// DW_AT_macros.
inline constexpr std::array<pepp::bts::AttributeSpecification, 7> unit_attributes{{
    {pepp::bts::AttributeNames::DW_AT_stmt_list, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_ranges, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_macros, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_name, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_comp_dir, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_producer, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_language, pepp::bts::AttributeForms::DW_FORM_data2},
}};
// A listing compile unit lacks DW_AT_ranges, causing address lookups to resolve to the source unit.
inline constexpr std::array<pepp::bts::AttributeSpecification, 5> listing_unit_attributes{{
    {pepp::bts::AttributeNames::DW_AT_stmt_list, pepp::bts::AttributeForms::DW_FORM_sec_offset},
    {pepp::bts::AttributeNames::DW_AT_name, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_comp_dir, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_producer, pepp::bts::AttributeForms::DW_FORM_string},
    {pepp::bts::AttributeNames::DW_AT_language, pepp::bts::AttributeForms::DW_FORM_data2},
}};
inline const std::array<pepp::bts::Abbreviation, 2> unit_abbreviations{{
    {1, pepp::bts::Tags::DW_TAG_compile_unit, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     {unit_attributes.begin(), unit_attributes.end()}},
    {2, pepp::bts::Tags::DW_TAG_compile_unit, pepp::bts::ChildrenDetermination::DW_CHILDREN_no,
     {listing_unit_attributes.begin(), listing_unit_attributes.end()}},
}};

// Write the attributes shared by every compile unit.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void describe_unit(const DwarfOutput<B, E> &out, pepp::bts::DebugInfoEntryWriter<E> &unit, std::string_view name) {
  unit.value({.string = name});
  unit.value({.string = out.directory});
  unit.value({.string = debugProducer});
  unit.value({.number = bits::to_underlying(pepp::bts::Languages::DW_LANG_Assembler)});
}
} // namespace detail

// Write a range list into .debug_rnglists with one range per section in prog.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
detail::WrittenUnit write_range_list(const DwarfOutput<B, E> &out,
                                     const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog) {
  std::vector<detail::SectionRelocation> relocations;
  pepp::bts::RangeListWriter<E> ranges(out.rnglists.data, out.address_size);
  const auto list = ranges.list_offset();
  for (const auto &[desc, lines] : prog) {
    // NOBITS has no data, so its extent comes from its addresses.
    const u64 size = desc.flags.z ? desc.byte_count : out.file.section_data[desc.section_index]->size();
    if (size == 0) continue;
    relocations.push_back({ranges.start_length(0, size), desc.section_index, 0, out.address_relocation});
  }
  ranges.end_list();
  ranges.finish();
  return {list, std::move(relocations)};
}

// Write the source's compile unit and append its relocations. abbrev_offset is into .debug_abbrev. line_unit,
// range_list, and macro_unit are into .debug_line, .debug_rnglists, and .debug_macro.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_source_unit(const DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name, size_t line_unit,
                       size_t range_list, size_t macro_unit, std::vector<detail::SectionRelocation> &relocations) {
  pepp::bts::CompileUnitWriter<E> unit(out.info.data, detail::unit_abbreviations[0], out.address_size,
                                       static_cast<u32>(abbrev_offset));
  relocations.push_back({unit.abbrev_offset_field(), out.abbrev.index, abbrev_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = line_unit}), out.line.index, line_unit, out.offset_relocation});
  relocations.push_back({unit.value({.number = range_list}), out.rnglists.index, range_list, out.offset_relocation});
  relocations.push_back({unit.value({.number = macro_unit}), out.macro.index, macro_unit, out.offset_relocation});
  detail::describe_unit(out, unit, name);
}

// Write a listing's compile unit and append its relocations. Unlike the source's unit, it has no DW_AT_ranges or
// DW_AT_macros.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_listing_unit(const DwarfOutput<B, E> &out, size_t abbrev_offset, std::string_view name, size_t line_unit,
                        std::vector<detail::SectionRelocation> &relocations) {
  pepp::bts::CompileUnitWriter<E> unit(out.info.data, detail::unit_abbreviations[1], out.address_size,
                                       static_cast<u32>(abbrev_offset));
  relocations.push_back({unit.abbrev_offset_field(), out.abbrev.index, abbrev_offset, out.offset_relocation});
  relocations.push_back({unit.value({.number = line_unit}), out.line.index, line_unit, out.offset_relocation});
  detail::describe_unit(out, unit, name);
}

// Fills the sections of debugSections: the line programs, the source's range list and macros, and a compile unit for
// each line program. Each listing gets a line program and a compile unit without DW_AT_ranges. Returns the source's
// line table, in section offsets.
template <typename Address>
std::vector<pepp::bts::LineRange> write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size, u32 address_relocation, u32 offset_relocation,
                      const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                      const IRMemoryAddressTable<Address> &addrs, bits::span<const Listing> listings,
                      const DebugLineFiles &files = {},
                      const std::vector<std::shared_ptr<const InlineMacroDefinition>> &macros = {}) {
  const auto name_or = [](const std::optional<std::string> &name, const char *fallback) -> std::string_view {
    return name && !name->empty() ? std::string_view(*name) : std::string_view(fallback);
  };
  const auto source_name = name_or(files.source, debugLineSourceFile);
  const auto directory = name_or(files.directory, ".");
  auto rows = detail::source_line_rows(prog, addrs);
  auto f = [&](auto &file) {
    if (!file) return;
    const DwarfOutput out(*file, address_size, address_relocation, offset_relocation, directory);
    const auto lines = write_line_units(out, source_name, listings, rows);
    const auto ranges = write_range_list(out, prog);
    const auto macro = write_macro_unit(out, lines.source, macros);
    const auto abbrev_offset = pepp::bts::write_abbreviations(out.abbrev.data, detail::unit_abbreviations);
    std::vector<detail::SectionRelocation> info;
    write_source_unit(out, abbrev_offset, source_name, lines.source, ranges.offset, macro.offset, info);
    for (size_t it = 0; it < listings.size(); ++it)
      write_listing_unit(out, abbrev_offset, listings[it].file, lines.listings.at(it), info);
    out.relocate(out.line, lines.relocations);
    out.relocate(out.rnglists, ranges.relocations);
    out.relocate(out.info, info);
    out.relocate(out.macro, macro.relocations);
  };
  std::visit(f, elf);
  return rows;
}

} // namespace pepp::tc
