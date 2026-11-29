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
  const auto linemaps = std::visit([](const auto &file) { return pepp::tc::read_line_mappings(*file); }, *elf);
  if (!linemaps) {
    std::cerr << "Failed to read line mappings: " << linemaps.error() << std::endl;
    return emit finished(1);
  }
  // An ET_REL's addresses are section offsets, so an address may match in several sections. Report the first.
  for (const auto address : _opts.addresses) {
    const auto lm = std::find_if(linemaps->cbegin(), linemaps->cend(),
                                 [address](const auto &in) { return in.address == static_cast<u64>(address); });
    if (lm == linemaps->cend()) std::cout << fmt::format("{:04x} => ??", address) << std::endl;
    else if (_opts.listing_numbers) std::cout << fmt::format("{:04x} => {}", address, lm->listing_line) << std::endl;
    else std::cout << fmt::format("{:04x} => {}", address, lm->source_line) << std::endl;
  }

  return emit finished(0);
}
