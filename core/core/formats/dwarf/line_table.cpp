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

#include "core/formats/dwarf/line_table.hpp"
#include <algorithm>
#include <iterator>
#include <numeric>
#include <tuple>

namespace {
std::tuple<u16, u64> address_key(const pepp::bts::LineRow &row) { return {row.section, row.start}; }
} // namespace

pepp::bts::LineTable::LineTable(std::vector<LineRow> rows)
    : _rows(std::move(rows)), _by_address(_rows.size()), _by_line(_rows.size()) {
  std::iota(_by_address.begin(), _by_address.end(), size_t{0});
  std::ranges::stable_sort(_by_address, {}, [&](size_t it) { return address_key(_rows[it]); });
  std::iota(_by_line.begin(), _by_line.end(), size_t{0});
  std::ranges::stable_sort(_by_line, {}, [&](size_t it) { return _rows[it].line; });
}

const pepp::bts::LineRow *pepp::bts::LineTable::find_address(u16 section, u64 address) const {
  // The last row starting at or before the address. Rows sharing a start are zero length except the last.
  const auto key = std::tuple(section, address);
  const auto after = std::ranges::upper_bound(_by_address, key, {}, [&](size_t it) { return address_key(_rows[it]); });
  if (after == _by_address.begin()) return nullptr;
  const auto &ret = _rows[*std::prev(after)];
  return ret.section == section && address < ret.end ? &ret : nullptr;
}
