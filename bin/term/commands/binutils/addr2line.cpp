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
  const auto name = _opts.listing_numbers ? pepp::tc::debugListingLineSection : pepp::tc::debugLineSection;
  const auto rows = std::visit([name](const auto &file) { return pepp::tc::read_line_rows(*file, name); }, *elf);
  if (!rows) {
    std::cerr << "Failed to read line mappings: " << rows.error() << std::endl;
    return emit finished(1);
  }
  // An ET_REL's addresses are section offsets, so an address may belong to several sections. Report the first.
  for (const auto address : _opts.addresses) {
    const auto at = static_cast<u64>(address);
    const auto row = std::ranges::find_if(*rows, [at](const auto &in) { return in.start <= at && at < in.end; });
    if (row == rows->cend()) std::cout << fmt::format("{:04x} => ??", address) << std::endl;
    else std::cout << fmt::format("{:04x} => {}", address, row->line) << std::endl;
  }

  return emit finished(0);
}
