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
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/formats/dwarf/line_program.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug_sections.hpp"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/object_code.hpp"

namespace pepp::tc::asmb {

// The file name of the source unit when DebugLineFiles::source is empty.
static inline const auto debugLineSourceFile = "source";

namespace detail {
// Like value_or(), but also replaces an empty string.
inline std::string_view name_or(const std::optional<std::string> &name, std::string_view fallback) {
  return name && !name->empty() ? std::string_view(*name) : fallback;
}
} // namespace detail

inline std::string_view source_unit_name(const DebugLineFiles &files) {
  return detail::name_or(files.source, debugLineSourceFile);
}

// Return the file name of a given listing type. files.listing is used for assembler listing if non-empty and other
// kinds replace the extension on that file. If files.listing is empty, the source file's extension is replaced instead.
std::string listing_file(const DebugLineFiles &files, ListingKind kind, std::string_view extension);

// Declaration coordinates (Section 2.14), with a file number of the source's line program.
struct DeclarationCoordinates {
  u32 file, line;
};

// The files named by the source's line program.
class DebugFileTable {
public:
  explicit DebugFileTable(const DebugLineFiles &files)
      : _context(files.context), _names{std::string(source_unit_name(files))} {}
  // Returns the presumed coordinates of a location, and adds its file to the table if new.
  DeclarationCoordinates coordinates(const support::SourceLocation &location);
  // Like coordinates(), but .loc directives override it. Returns nullopt before a file's first .loc.
  std::optional<DeclarationCoordinates> instruction_coordinates(const support::SourceLocation &location);
  // Returns the file number, and adds the file to the table if new.
  u32 file_number(support::SourceFileID file);
  // The source, then each other file in order of first use.
  bits::span<const std::string> names() const { return _names; }

private:
  const Context *_context;
  std::vector<std::string> _names;
};

namespace detail {
pepp::bts::LineProgramHeader debug_line_header(u8 address_size, std::string_view directory, std::string_view file,
                                               bits::span<const std::string> other_files = {});

// Returns the source line table of prog, in section order.
template <typename Address>
std::vector<pepp::bts::LineRange>
source_line_rows(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                 const IRMemoryAddressTable<Address> &addrs, DebugFileTable &file_table) {
  std::vector<pepp::bts::LineRange> ret;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      // A symbol-only line's size-0 entry would shadow the line it labels.
      if (line->type() == static_cast<int>(MachineIR::Type::Symbol)) continue;
      const auto it = addrs.find(line);
      if (line->location.physical_line() == 0 || it == addrs.cend()) continue;
      const auto coordinates =
          desc.flags.x ? file_table.instruction_coordinates(line->location) : file_table.coordinates(line->location);
      if (!coordinates) continue;
      ret.push_back({.line = coordinates->line,
                     .section = desc.section_index,
                     .start = it->second.address,
                     .end = u64(it->second.address) + it->second.size,
                     .file = coordinates->file});
    }
  }
  return ret;
}
} // namespace detail

// The line programs written by write_line_units, as offsets in .debug_line.
struct LineUnits {
  size_t source;
  // Indexed like the listings passed to write_line_units.
  std::vector<size_t> listings;
};

// Write the source line program, then one line program per listing, into .debug_line. Within each program, each run of
// rows in one section gets its own sequence, whose initial address is relocated against the section's STT_SECTION
// symbol.
// Advances assume the linker does not apply relaxations.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
LineUnits write_line_units(DwarfOutput<B, E> &out, const DebugFileTable &file_table, bits::span<const Listing> listings,
                           bits::span<const pepp::bts::LineRange> source_rows) {
  LineUnits ret;
  const auto write_unit = [&](std::string_view name, bits::span<const pepp::bts::LineRange> rows,
                              bits::span<const std::string> other_files) {
    pepp::bts::LineProgramWriter<E> writer(
        out.line.data, detail::debug_line_header(out.address_size, out.directory, name, other_files));
    for (size_t first = 0, last = 0; first < rows.size(); first = last) {
      const u16 section = rows[first].section;
      const auto first_operand = writer.address_operands().size();
      for (; last < rows.size() && rows[last].section == section; ++last)
        writer.row(rows[last].start, rows[last].end - rows[last].start, rows[last].file, rows[last].line);
      // A linker places each section on its own, so a sequence must not continue into the next one.
      writer.end_sequence();
      const auto &operands = writer.address_operands();
      for (auto it = first_operand; it < operands.size(); ++it)
        out.line.relocations.push_back({operands[it].offset, section, operands[it].address, out.address_relocation});
    }
    return writer.finish();
  };
  ret.source = write_unit(file_table.names().front(), source_rows, file_table.names().subspan(1));
  for (const auto &listing : listings) ret.listings.push_back(write_unit(listing.file, listing.rows, {}));
  return ret;
}

} // namespace pepp::tc::asmb
