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
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/formats/dwarf/line_program.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/integers.h"
#include "core/langs/asmb/codegen.hpp"
#include "core/langs/asmb/debug_sections.hpp"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"

namespace pepp::tc {

// Default file names of the source and listing line program units, which share .debug_line.
static inline const auto debugLineSourceFile = "source";
static inline const auto debugLineListingFile = "listing";

// Return the file name of a given listing type. files.listing is used for assembler listing if non-empty and other
// kinds replace the extension on that file. If files.listing is empty, the source file's extension is replaced instead.
std::string listing_file(const DebugLineFiles &files, ListingKind kind, std::string_view extension);

namespace detail {
pepp::bts::LineProgramHeader debug_line_header(u8 address_size, std::string_view directory, std::string_view file);

// Row numbers are 0-indexed, while line numbers are 1-indexed, so 0 means "no line number".
inline u32 source_line(const LinearIR &line) {
  return line.source_interval.valid() ? 1 + line.source_interval.lower().row : 0;
}
// Returns the source line table of prog, in section order.
template <typename Address>
std::vector<pepp::bts::LineRange> source_line_rows(const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                                   const IRMemoryAddressTable<Address> &addrs) {
  std::vector<pepp::bts::LineRange> ret;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      // A symbol-only line's size-0 entry would shadow the line it labels.
      if (line->type() == static_cast<int>(LinearIRType::Symbol)) continue;
      const auto it = addrs.find(line.get());
      if (const u32 number = source_line(*line); number != 0 && it != addrs.cend())
        ret.push_back({.line = number,
                       .section = desc.section_index,
                       .start = it->second.address,
                       .end = (u32)(it->second.address + it->second.size)});
    }
  }
  return ret;
}
} // namespace detail

// The line programs written by write_line_units, as offsets in .debug_line, with the relocations of their
// DW_LNE_set_address operands.
struct LineUnits {
  size_t source;
  // Indexed like the listings passed to write_line_units.
  std::vector<size_t> listings;
  std::vector<detail::SectionRelocation> relocations;
};

// Write the source line program, then one line program per listing, into .debug_line. Within each program, each run of
// rows in one section gets its own sequence, whose initial address is relocated against the section's STT_SECTION
// symbol.
// Advances assume the linker does not apply relaxations.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E, typename Address>
LineUnits write_line_units(pepp::bts::PackedGrowableElfFile<B, E> &file, u8 address_size, std::string_view directory,
                           std::string_view source_name, bits::span<const Listing> listings,
                           const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                           const IRMemoryAddressTable<Address> &addrs) {
  const auto line_index = detail::reserved_section(file, debugLineSection);
  LineUnits ret;
  const auto write_unit = [&](std::string_view name, bits::span<const pepp::bts::LineRange> rows) {
    pepp::bts::LineProgramWriter<E> writer(*file.section_data[line_index],
                                           detail::debug_line_header(address_size, directory, name));
    for (size_t first = 0, last = 0; first < rows.size(); first = last) {
      const u16 section = rows[first].section;
      const auto first_operand = writer.address_operands().size();
      for (; last < rows.size() && rows[last].section == section; ++last)
        writer.row(rows[last].start, rows[last].end - rows[last].start, 1, rows[last].line);
      // A linker places each section on its own, so a sequence must not continue into the next one.
      writer.end_sequence();
      const auto &operands = writer.address_operands();
      for (auto it = first_operand; it < operands.size(); ++it)
        ret.relocations.push_back({operands[it].offset, section, operands[it].address});
    }
    return writer.finish();
  };
  ret.source = write_unit(source_name, detail::source_line_rows(prog, addrs));
  for (const auto &listing : listings) ret.listings.push_back(write_unit(listing.file, listing.rows));
  return ret;
}

// Returns the line table of each unit in elf, keyed by file name.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::expected<std::multimap<std::string, pepp::bts::LineTable>, std::string>
read_line_tables(const pepp::bts::PackedElf<B, E> &elf) {
  return pepp::bts::read_line_tables(pepp::bts::ElfLineSection(elf));
}

} // namespace pepp::tc
