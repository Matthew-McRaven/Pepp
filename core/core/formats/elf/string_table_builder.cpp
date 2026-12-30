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

#include "core/formats/elf/string_table_builder.hpp"
#include <algorithm>
#include <numeric>
#include <ranges>
#include "core/math/bitmanip/strings.hpp"

namespace {
// Order by reversed text, descending, so that each tail follows the names ending with it.
bool comes_before(std::string_view lhs, std::string_view rhs) {
  // Compare as u8, since char is signed on some hosts.
  const auto to_u8 = [](char c) { return static_cast<u8>(c); };
  return std::ranges::lexicographical_compare(rhs | std::views::reverse, lhs | std::views::reverse, {}, to_u8, to_u8);
}
} // namespace

u32 pepp::bts::StringTableBuilder::add(std::string_view name) {
  name = bits::until_nul(name);
  if (name.empty()) return 0;
  _names.push_back(name);
  return static_cast<u32>(_names.size() - 1);
}

std::vector<char> pepp::bts::StringTableBuilder::finalize() {
  std::vector<u32> order(_names.size() - 1);
  std::iota(order.begin(), order.end(), u32{1});
  std::ranges::sort(order, comes_before, [this](u32 index) { return _names[index]; });

  std::vector<char> table{'\0'};
  _offsets.assign(_names.size(), 0);
  std::string_view previous;
  for (const u32 index : order) {
    const auto name = _names[index];
    if (!previous.ends_with(name)) {
      table.insert(table.end(), name.begin(), name.end());
      table.push_back('\0');
      previous = name;
    }
    _offsets[index] = static_cast<u32>(table.size() - name.size() - 1);
  }
  return table;
}

u32 pepp::bts::StringTableBuilder::offset(u32 index) const { return _offsets.at(index); }
