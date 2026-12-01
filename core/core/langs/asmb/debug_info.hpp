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
#include <expected>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/info.hpp"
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

} // namespace detail

// Write a range list into .debug_rnglists with one range per section in prog.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
detail::WrittenUnit write_range_list(pepp::bts::PackedGrowableElfFile<B, E> &file, u8 address_size,
                                     const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog) {
  std::vector<detail::SectionRelocation> relocations;
  pepp::bts::RangeListWriter<E> ranges(*file.section_data[detail::reserved_section(file, debugRnglistsSection)],
                                       address_size);
  const auto list = ranges.list_offset();
  for (const auto &[desc, lines] : prog) {
    // NOBITS has no data, so its extent comes from its addresses.
    const u64 size = desc.flags.z ? desc.byte_count : file.section_data[desc.section_index]->size();
    if (size == 0) continue;
    relocations.push_back({ranges.start_length(0, size), desc.section_index, 0});
  }
  ranges.end_list();
  ranges.finish();
  return {list, std::move(relocations)};
}

// Write the abbreviations, then a compile unit for each line program in lines. Only the source's unit refers to
// range_list and macro_unit. Returns the relocations of .debug_info.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::vector<detail::SectionRelocation>
write_compile_units(pepp::bts::PackedGrowableElfFile<B, E> &file, u8 address_size, std::string_view directory,
                    std::string_view source_name, std::string_view listing_name, const LineUnits &lines,
                    size_t range_list, size_t macro_unit) {
  using enum pepp::bts::AttributeForms;
  const auto abbrev_index = detail::reserved_section(file, debugAbbrevSection);
  const auto line_index = detail::reserved_section(file, debugLineSection);
  const auto abbrevs = pepp::bts::write_abbreviations(*file.section_data[abbrev_index], detail::unit_abbreviations);
  auto &info = *file.section_data[detail::reserved_section(file, debugInfoSection)];
  pepp::bts::CompileUnitWriter<E> unit(info, address_size, static_cast<u32>(abbrevs));
  unit.entry(detail::unit_abbreviations[0].code);
  std::vector<detail::SectionRelocation> ret{
      {unit.abbrev_offset_field(), abbrev_index, abbrevs},
      {unit.value(DW_FORM_sec_offset, {.number = lines.source}), line_index, lines.source},
      {unit.value(DW_FORM_sec_offset, {.number = range_list}), detail::reserved_section(file, debugRnglistsSection),
       range_list},
      {unit.value(DW_FORM_sec_offset, {.number = macro_unit}), detail::reserved_section(file, debugMacroSection),
       macro_unit},
  };
  const auto describe = [&](pepp::bts::CompileUnitWriter<E> &writer, std::string_view name) {
    writer.value(DW_FORM_string, {.string = name});
    writer.value(DW_FORM_string, {.string = directory});
    writer.value(DW_FORM_string, {.string = debugProducer});
    writer.value(DW_FORM_data2, {.number = bits::to_underlying(pepp::bts::Languages::DW_LANG_Assembler)});
    writer.finish();
  };
  describe(unit, source_name);
  if (lines.listing) {
    pepp::bts::CompileUnitWriter<E> listing_cu(info, address_size, static_cast<u32>(abbrevs));
    listing_cu.entry(detail::unit_abbreviations[1].code);
    ret.push_back({listing_cu.abbrev_offset_field(), abbrev_index, abbrevs});
    ret.push_back({listing_cu.value(DW_FORM_sec_offset, {.number = *lines.listing}), line_index, *lines.listing});
    describe(listing_cu, listing_name);
  }
  return ret;
}

// Fills the sections of debugSections: the line programs, the source's range list and macros, and a compile unit for
// each line program. If `listing` is non-null, the listing gets a line program and a compile unit without
// DW_AT_ranges.
template <typename Address>
void write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size, u32 address_relocation, u32 offset_relocation,
                      const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                      const IRMemoryAddressTable<Address> &addrs, const IR2ListingLineMap *listing,
                      const DebugLineFiles &files = {},
                      const std::vector<std::shared_ptr<const InlineMacroDefinition>> &macros = {}) {
  const auto name_or = [](const std::optional<std::string> &name, const char *fallback) -> std::string_view {
    return name && !name->empty() ? std::string_view(*name) : std::string_view(fallback);
  };
  const auto source_name = name_or(files.source, debugLineSourceFile);
  const auto listing_name = name_or(files.listing, debugLineListingFile);
  const auto directory = name_or(files.directory, ".");
  auto f = [&](auto &file) {
    if (!file) return;
    using File = std::remove_cvref_t<decltype(*file)>;
    constexpr auto B = File::elf_bits;
    constexpr auto E = File::elf_endian;
    const auto lines =
        write_line_units(*file, address_size, directory, source_name, listing_name, prog, addrs, listing);
    const auto ranges = write_range_list(*file, address_size, prog);
    const auto macro = write_macro_unit(*file, lines.source, macros);
    const auto info = write_compile_units(*file, address_size, directory, source_name, listing_name, lines,
                                          ranges.offset, macro.offset);

    const auto relocate = [&](const char *name, u32 type, const std::vector<detail::SectionRelocation> &relocations) {
      detail::write_section_relocations<B, E>(*file, detail::reserved_section(*file, name), name, type, relocations);
    };
    relocate(debugLineSection, address_relocation, lines.relocations);
    relocate(debugRnglistsSection, address_relocation, ranges.relocations);
    relocate(debugInfoSection, offset_relocation, info);
    relocate(debugMacroSection, offset_relocation, macro.relocations);
  };
  std::visit(f, elf);
}

// Returns the DW_AT_name of every compile unit with DW_AT_ranges.
// CUs without ranges are treated as non-owning for the sake of addr2line.
// This design allows multiple files to map to the same addresses, useful for pepb/peph/pepl listing files.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::expected<std::set<std::string>, std::string> files_with_ranges(const pepp::bts::PackedElf<B, E> &elf) {
  const auto info = pepp::bts::section_bytes(elf, pepp::bts::find_named_section(elf, debugInfoSection));
  const auto abbrev = pepp::bts::section_bytes(elf, pepp::bts::find_named_section(elf, debugAbbrevSection));
  std::set<std::string> ret;
  for (const auto &unit : pepp::bts::CompileUnitReader<E>(info, abbrev)) {
    if (!unit) return std::unexpected(unit.error());
    const auto *name = unit->find(pepp::bts::AttributeNames::DW_AT_name);
    if (name && unit->find(pepp::bts::AttributeNames::DW_AT_ranges)) ret.emplace(name->string);
  }
  return ret;
}

} // namespace pepp::tc
