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

#include "core/sim/cores/cpu/pep/flat_profile.hpp"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <tuple>
#include <variant>
#include "core/formats/dwarf/symbols.hpp"

void FlatProfile::add_program(const pepp::bts::AnyElfGroup &group) {
  const auto add_file = [this](const auto &elf) {
    const auto units = pepp::bts::read_symbols(elf);
    if (!units) throw std::runtime_error(units.error());
    for (const auto &unit : *units) {
      for (const auto &symbol : unit.symbols) {
        if (symbol.size == 0) continue;
        _ranges.push_back({.addresses = {symbol.value, symbol.value + symbol.size - 1}, .name_index = _names.size()});
        _names.emplace_back(symbol.name);
        _has_debug_info = true;
      }
    }
  };
  const auto add_files = [&](const auto &files) {
    for (u32 id = 1; id <= files->size(); ++id) add_file(files->file(pepp::bts::ElfFileID(id)));
  };
  std::visit(add_files, group);
}

void FlatProfile::add_operating_system(const pepp::bts::AnyElfGroup &group) {
  const auto add_segments = [this](const auto &files) {
    for (const auto &[_, addresses] : pepp::bts::loadable_segments(*files))
      _ranges.push_back({.addresses = {addresses.lower(), addresses.upper()}, .name_index = _operating_system});
  };
  std::visit(add_segments, group);
}

std::vector<FunctionSteps> FlatProfile::functions(std::span<const u64> counts) const {
  auto ranges = _ranges;
  const auto start = [](const Range &range) { return range.addresses.lower(); };
  std::ranges::stable_sort(ranges, {}, start);
  // An address belongs to the range with the nearest start at or below it.
  const auto name_index_at = [&](u64 address) {
    const auto after = std::ranges::upper_bound(ranges, address, {}, start);
    if (after == ranges.begin()) return _unknown;
    const auto &range = *std::prev(after);
    return pepp::core::contains(range.addresses, address) ? range.name_index : _unknown;
  };

  std::vector<FunctionSteps> ret;
  for (const auto &name : _names) ret.push_back({.name = name});
  for (std::size_t address = 0; address < counts.size(); ++address)
    if (counts[address] != 0) ret[name_index_at(address)].steps += counts[address];
  std::erase_if(ret, [](const FunctionSteps &function) { return function.steps == 0; });
  std::ranges::stable_sort(ret, [](const FunctionSteps &lhs, const FunctionSteps &rhs) {
    return std::tuple(rhs.steps, lhs.name) < std::tuple(lhs.steps, rhs.name);
  });
  return ret;
}
