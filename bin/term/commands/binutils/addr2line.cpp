/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "addr2line.hpp"
#include <fmt/format.h>
#include <iostream>
#include <optional>
#include <variant>
#include <vector>
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"

Addr2LineTask::Addr2LineTask(Options &opts, QObject *parent) : Task(parent), _opts(opts) {}

void Addr2LineTask::run() {
  const auto source = pepp::bts::MappedFileSource::open(_opts.elffile);
  const auto elf = source ? pepp::bts::try_open_input_elf(source) : std::nullopt;
  if (!elf) {
    std::cerr << "Failed to open elf file: " << _opts.elffile << std::endl;
    return emit finished(1);
  }
  const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); }, *elf);
  if (!tables) {
    std::cerr << "Failed to read line tables: " << tables.error() << std::endl;
    return emit finished(1);
  }
  std::vector<const pepp::bts::LineTable *> searched;
  if (!_opts.listing.empty()) {
    const auto [first, last] = tables->equal_range(_opts.listing);
    if (first == last) {
      std::cerr << "No line table for listing: " << _opts.listing << std::endl;
      return emit finished(1);
    }
    for (auto it = first; it != last; ++it) searched.push_back(&it->second);
  } else {
    // Skip tables whose compile unit has no addresses, so that a listing does not shadow its source.
    const auto files = std::visit([](const auto &file) { return pepp::bts::files_with_addresses(*file); }, *elf);
    if (files)
      for (const auto &[name, table] : *tables)
        if (files->contains(name)) searched.push_back(&table);
    // .debug_info may be absent, or use forms CompileUnitReader cannot decode (e.g., GNU as's DW_FORM_strp).
    if (searched.empty())
      for (const auto &[name, table] : *tables) searched.push_back(&table);
  }

  // A linked file's ranges are absolute. An ET_REL's are offsets in the section that relocates their sequence, so try
  // every section. Only report the first matching range.
  const auto section_count = std::visit([](const auto &file) { return file->section_headers.size(); }, *elf);
  const auto find = [&](u64 address) -> const pepp::bts::LineRange * {
    for (const auto *table : searched) {
      if (const auto *range = table->find_address(bits::to_underlying(pepp::bts::SectionIndices::SHN_ABS), address))
        return range;
      for (u16 section = 1; section < section_count; ++section)
        if (const auto *range = table->find_address(section, address)) return range;
    }
    return nullptr;
  };
  for (const auto address : _opts.addresses) {
    if (const auto *range = find(static_cast<u64>(address)))
      std::cout << fmt::format("{:04x} => {}", address, range->line) << std::endl;
    else std::cout << fmt::format("{:04x} => ??", address) << std::endl;
  }

  return emit finished(0);
}
