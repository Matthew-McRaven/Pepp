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
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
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

// Returns files.listing if non-empty. Otherwise, returns the source file with its extension replaced by extension.
std::string listing_file(const DebugLineFiles &files, std::string_view extension);

namespace detail {
pepp::bts::LineProgramHeader debug_line_header(u8 address_size, std::string_view directory, std::string_view file);

// Row numbers are 0-indexed, while line numbers are 1-indexed, so 0 means "no line number".
inline u32 source_line(const LinearIR &line) {
  return line.source_interval.valid() ? 1 + line.source_interval.lower().row : 0;
}
inline u32 listing_line(const IR2ListingLineMap &listing, const LinearIR &line) {
  const auto it = listing.find(&line);
  return it != listing.cend() ? 1 + it->second : 0;
}
// The [address, address + length) of a line's row or nullopt if the line is not addressable. For listings, symbol-only
// lines and lines with suppressed object code have length 0.
template <typename Address>
std::optional<std::pair<u64, u64>> row_extent(const IRMemoryAddressTable<Address> &addrs, const LinearIR &line,
                                              bool for_listing) {
  const auto *symbol = dynamic_cast<const SymbolLine *>(&line);
  if (for_listing && symbol && symbol->symbol.entry->value)
    return std::pair<u64, u64>{symbol->symbol.entry->value->value().bitPattern, 0};
  const auto it = addrs.find(&line);
  if (it == addrs.cend()) return std::nullopt;
  return std::pair<u64, u64>{it->second.address, for_listing && object_code_suppressed(line) ? 0 : it->second.size};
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

// Write the source line program, then one line program per listing, into .debug_line. Within each program, each
// section gets its own sequence, whose initial address is relocated against the section's STT_SECTION symbol.
// Advances assume the linker does not apply relaxations.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E, typename Address>
LineUnits write_line_units(pepp::bts::PackedGrowableElfFile<B, E> &file, u8 address_size, std::string_view directory,
                           std::string_view source_name, bits::span<const Listing> listings,
                           const std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                           const IRMemoryAddressTable<Address> &addrs) {
  const auto line_index = detail::reserved_section(file, debugLineSection);
  LineUnits ret;
  const auto write_unit = [&](std::string_view name, const IR2ListingLineMap *listing) {
    const bool for_listing = listing != nullptr;
    pepp::bts::LineProgramWriter<E> writer(*file.section_data[line_index],
                                           detail::debug_line_header(address_size, directory, name));
    for (const auto &[desc, lines] : prog) {
      const auto first_operand = writer.address_operands().size();
      for (const auto &line : lines) {
        const auto extent = detail::row_extent(addrs, *line, for_listing);
        if (!extent) continue;
        const u32 number = for_listing ? detail::listing_line(*listing, *line) : detail::source_line(*line);
        if (number != 0) writer.row(extent->first, extent->second, 1, number);
      }
      // A linker places each section on its own, so a sequence must not continue into the next one.
      writer.end_sequence();
      const auto &operands = writer.address_operands();
      for (auto it = first_operand; it < operands.size(); ++it)
        ret.relocations.push_back({operands[it].offset, desc.section_index, operands[it].address});
    }
    return writer.finish();
  };
  ret.source = write_unit(source_name, nullptr);
  for (const auto &listing : listings) ret.listings.push_back(write_unit(listing.file, &listing.rows));
  return ret;
}

// Returns the line tables of elf, keyed by file name.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::expected<std::map<std::string, pepp::bts::LineTable>, std::string>
read_line_tables(const pepp::bts::PackedElf<B, E> &elf) {
  return pepp::bts::read_line_tables(pepp::bts::ElfLineSection(elf));
}

} // namespace pepp::tc
