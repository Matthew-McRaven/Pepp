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
#include <vector>

namespace pepp::bts {

template <typename T> void sort_unique(std::vector<T> &values) {
  std::ranges::sort(values);
  values.erase(std::ranges::unique(values).begin(), values.end());
}

// Inserts into a sorted vector, before any equal value.
template <typename T> void insert_sorted(std::vector<T> &values, const T &value) {
  values.insert(std::ranges::lower_bound(values, value), value);
}

// Inserts into a sorted vector unless it already has an equal value.
template <typename T> void insert_sorted_unique(std::vector<T> &values, const T &value) {
  const auto at = std::ranges::lower_bound(values, value);
  if (at == values.end() || *at != value) values.insert(at, value);
}

} // namespace pepp::bts
