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
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/formats/dwarf/line_program.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/integers.h"
#include "core/langs/asmb/context.hpp"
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

// Return the name of the file holding the assembly. For a compiler, it is the source's stem plus ".s".
std::string assembly_file(const DebugLineFiles &files);

// Declaration coordinates (Section 2.14), with a file number of one line program.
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

// Returns a line table of a program, in section order. Omits lines without coordinates.
template <typename Address, typename CoordinatesOf>
std::vector<pepp::bts::LineRow>
line_rows(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
          const IRMemoryAddressTable<Address> &addrs, const CoordinatesOf &coordinates_of) {
  std::vector<pepp::bts::LineRow> ret;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      // A symbol-only line's size-0 entry would shadow the line it labels.
      if (line->type() == static_cast<int>(MachineIR::Type::Symbol)) continue;
      const auto it = addrs.find(line);
      if (it == addrs.cend()) continue;
      const std::optional<DeclarationCoordinates> coordinates = coordinates_of(desc, *line);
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

// Returns the .loc location in effect at each line. Lines before the first .loc are absent, so empty means no .loc.
std::unordered_map<const MachineIR *, support::PresumedLocation> loc_locations(const Context &context);

// Returns the source line table of prog, in section order.
template <typename Address>
std::vector<pepp::bts::LineRow>
source_line_rows(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                 const IRMemoryAddressTable<Address> &addrs, const DebugLineFiles &files, DebugFileTable &file_table) {
  std::unordered_map<const MachineIR *, support::PresumedLocation> locations;
  if (files.context) locations = loc_locations(*files.context);
  const auto coordinates_of = [&](const SectionDescriptor &desc,
                                  const MachineIR &line) -> std::optional<DeclarationCoordinates> {
    if (line.location.physical_line() == 0) return std::nullopt;
    else if (!desc.flags.x || locations.empty()) return file_table.coordinates(line.location);
    else if (const auto it = locations.find(&line); it == locations.end()) return std::nullopt;
    else return DeclarationCoordinates{file_table.file_number(it->second.file), it->second.line};
  };
  return line_rows(prog, addrs, coordinates_of);
}

// Returns the 1-based position of each line in the output of format_source().
std::unordered_map<const MachineIR *, u32> compiled_line_numbers(std::span<MachineIR *const> program);

// Returns the assembly's line table, or nothing for preprocessed text or a copy of the source's rows.
template <typename Address>
std::vector<pepp::bts::LineRow>
assembly_line_rows(const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                   const IRMemoryAddressTable<Address> &addrs, const DebugLineFiles &files,
                   bits::span<const pepp::bts::LineRow> source_rows) {
  if (!files.context || files.origin == AssemblyOrigin::Preprocessor) return {};
  const bool compiled = files.origin == AssemblyOrigin::Compiler;
  std::unordered_map<const MachineIR *, u32> numbers;
  if (compiled) numbers = compiled_line_numbers(files.context->lines());
  const auto coordinates_of = [&](const SectionDescriptor &,
                                  const MachineIR &line) -> std::optional<DeclarationCoordinates> {
    const u32 number = compiled ? numbers.at(&line) : line.location.physical_line();
    if (number == 0) return std::nullopt;
    else return DeclarationCoordinates{1, number};
  };
  auto ret = line_rows(prog, addrs, coordinates_of);
  if (!compiled && std::ranges::equal(ret, source_rows)) return {};
  else return ret;
}
} // namespace detail

// Append a line program to .debug_line and return its offset. Advances assume the linker does not apply relaxations.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
size_t write_line_program(DwarfOutput<B, E> &out, std::string_view name, bits::span<const std::string> other_files,
                          bits::span<const pepp::bts::LineRow> rows) {
  pepp::bts::LineProgramWriter<E> writer(out.line.data,
                                         detail::debug_line_header(out.address_size, out.directory, name, other_files));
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
}

} // namespace pepp::tc::asmb
