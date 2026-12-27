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
#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <vector>
#include "../../integers.h"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/line_program.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

// A line number program section of an ELF file, with the relocations targeting its DW_LNE_set_address operands.
template <ElfBits B, ElfEndian E> class ElfLineSection {
public:
  // name selects a line program section other than .debug_line.
  explicit ElfLineSection(const PackedElf<B, E> &elf, const char *name = ".debug_line");

  LineProgramUnitReader<E> units() const noexcept;
  // Returns SHN_ABS if no relocation targets the DW_LNE_set_address operand at address_operand in unit's program.
  u16 section_of(const LineProgramUnit &unit, std::optional<size_t> address_operand) const;

private:
  u16 _index;
  bits::span<const u8> _data, _line_str;
  std::map<u64, u16> _relocated;
};

// A row of a line program with the addresses it covers, [start, end). If section is SHN_ABS, start and end are absolute
// addresses. Otherwise they are the section's sh_addr plus an offset.
struct LineRange {
  u32 line = 0;
  u16 section = 0;
  u64 start = 0, end = 0;
  // Indexes the unit's file table.
  u32 file = 1;
  bool operator==(const LineRange &) const = default;
};

// A searchable version of a line number program.
class LineTable {
public:
  // ranges must be in program order.
  explicit LineTable(std::vector<LineRange> ranges);

  // In program order.
  bits::span<const LineRange> ranges() const noexcept { return _ranges; }
  // Returns the range containing containg the address, or null.
  const LineRange *find_address(u16 section, u64 address) const;
  // Return a view over LineRange which have the given line number.
  auto find_line(u32 line) const {
    const auto line_of = [this](size_t it) { return _ranges[it].line; };
    const auto [first, last] = std::ranges::equal_range(_by_line, line, {}, line_of);
    return std::ranges::subrange(first, last) |
           std::views::transform([this](size_t it) -> const LineRange & { return _ranges[it]; });
  }

private:
  std::vector<LineRange> _ranges;
  // Indices into _ranges, sorted by (section, start). Ties retain program order.
  std::vector<size_t> _by_address;
  // Indices into _ranges, sorted by line. Ties retain program order.
  std::vector<size_t> _by_line;
};

// Returns the line table of each unit, keyed by its primary file. Units sharing a file name (e.g., two objects
// assembled from stdin, then linked) keep separate tables, in section order.
template <ElfBits B, ElfEndian E>
std::expected<std::multimap<std::string, LineTable>, std::string> read_line_tables(const ElfLineSection<B, E> &line) {
  std::multimap<std::string, LineTable> ret;
  const auto units = line.units();
  for (auto unit = units.begin(); unit != units.end(); ++unit) {
    if (!*unit) return std::unexpected(unit->error());
    std::vector<LineRange> ranges;
    const LineProgramRangeReader<E> rows(**unit);
    for (auto it = rows.begin(); it != rows.end(); ++it) {
      if (!*it) return std::unexpected(it->error());
      ranges.push_back({.line = static_cast<u32>((*it)->line),
                        .section = line.section_of(**unit, it.address_operand()),
                        .start = (*it)->address,
                        .end = it.end_address(),
                        .file = static_cast<u32>((*it)->file)});
    }
    const auto &files = (*unit)->header.files;
    ret.emplace(files.empty() ? std::string() : files.front().path, LineTable(std::move(ranges)));
  }
  return ret;
}

// Returns the line table of each unit in elf's .debug_line.
template <ElfBits B, ElfEndian E>
std::expected<std::multimap<std::string, LineTable>, std::string> read_line_tables(const PackedElf<B, E> &elf) {
  return read_line_tables(ElfLineSection(elf));
}

// Returns the DW_AT_name of every compile unit with code addresses. Per Section 2.17, those units have DW_AT_low_pc or
// DW_AT_ranges.
template <ElfBits B, ElfEndian E>
std::expected<std::set<std::string>, std::string> files_with_addresses(const PackedElf<B, E> &elf) {
  using enum AttributeNames;
  const auto info = section_bytes(elf, find_named_section(elf, ".debug_info"));
  const auto abbrev = section_bytes(elf, find_named_section(elf, ".debug_abbrev"));
  std::set<std::string> ret;
  for (const auto &unit : CompileUnitReader<E>(info, abbrev)) {
    if (!unit) return std::unexpected(unit.error());
    const auto *name = unit->find(DW_AT_name);
    if (name && (unit->find(DW_AT_low_pc) || unit->find(DW_AT_ranges))) ret.emplace(name->string);
  }
  return ret;
}

template <ElfBits B, ElfEndian E>
ElfLineSection<B, E>::ElfLineSection(const PackedElf<B, E> &elf, const char *name)
    : _index(find_named_section(elf, name)), _data(section_bytes(elf, _index)),
      _line_str(section_bytes(elf, find_named_section(elf, ".debug_line_str"))),
      _relocated(relocation_symbol_sections(elf, _index)) {}
template <ElfBits B, ElfEndian E> LineProgramUnitReader<E> ElfLineSection<B, E>::units() const noexcept {
  return {_data, _line_str};
}
template <ElfBits B, ElfEndian E>
u16 ElfLineSection<B, E>::section_of(const LineProgramUnit &unit, std::optional<size_t> address_operand) const {
  if (address_operand) {
    const auto program_start = static_cast<u64>(unit.program.data() - _data.data());
    if (const auto it = _relocated.find(program_start + *address_operand); it != _relocated.cend()) return it->second;
  }
  return bits::to_underlying(SectionIndices::SHN_ABS);
}

} // namespace pepp::bts
