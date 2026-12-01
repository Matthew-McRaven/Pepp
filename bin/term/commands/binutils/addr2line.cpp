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
#include <algorithm>
#include <fmt/format.h>
#include <iostream>
#include <optional>
#include <variant>
#include <vector>
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/asmb/debug_line.hpp"

Addr2LineTask::Addr2LineTask(Options &opts, QObject *parent) : Task(parent), _opts(opts) {}

void Addr2LineTask::run() {
  const auto source = pepp::bts::MappedFileSource::open(_opts.elffile);
  const auto elf = source ? pepp::bts::try_open_input_elf(source) : std::nullopt;
  if (!elf) {
    std::cerr << "Failed to open elf file: " << _opts.elffile << std::endl;
    return emit finished(1);
  }
  // Source line programs are in .debug_line, while listing line programs are not.
  const auto tables = std::visit(
      [&](const auto &file) {
        if (_opts.listing.empty()) return pepp::bts::read_line_tables(pepp::bts::ElfLineSection(*file));
        return pepp::tc::read_line_tables(*file);
      },
      *elf);
  if (!tables) {
    std::cerr << "Failed to read line tables: " << tables.error() << std::endl;
    return emit finished(1);
  }
  std::vector<const pepp::bts::LineTable *> searched;
  if (_opts.listing.empty()) {
    for (const auto &[_, table] : *tables) searched.push_back(&table);
  } else if (const auto it = tables->find(_opts.listing); it != tables->end()) {
    searched.push_back(&it->second);
  } else {
    std::cerr << "No line table for listing: " << _opts.listing << std::endl;
    return emit finished(1);
  }
  // An ET_REL's addresses are section offsets, so an address may belong to several sections. Report the first.
  for (const auto address : _opts.addresses) {
    const auto at = static_cast<u64>(address);
    std::optional<u32> line;
    for (const auto *table : searched) {
      const auto ranges = table->ranges();
      const auto range = std::ranges::find_if(ranges, [at](const auto &in) { return in.start <= at && at < in.end; });
      if (range != ranges.end()) {
        line = range->line;
        break;
      }
    }
    if (!line) std::cout << fmt::format("{:04x} => ??", address) << std::endl;
    else std::cout << fmt::format("{:04x} => {}", address, *line) << std::endl;
  }

  return emit finished(0);
}
