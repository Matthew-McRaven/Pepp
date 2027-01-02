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

#include <numeric>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// Rows of differing lengths, stored one after another in a single vector.
template <class T> class RaggedArray {
public:
  RaggedArray() = default;
  // Takes (row, element) pairs, and keeps their order within each row.
  // Throws std::out_of_range if the row of a pair is not less than the row count.
  RaggedArray(std::size_t rows, std::span<const std::pair<u32, T>> elements);
  // Returns the number of rows.
  std::size_t size() const noexcept { return _offsets.empty() ? 0 : _offsets.size() - 1; }
  // Throws std::out_of_range if the row is not less than size().
  std::span<const T> operator[](u32 row) const;

private:
  std::vector<T> _elements;
  // Row n is _elements[_offsets[n], _offsets[n + 1]).
  std::vector<u32> _offsets;
};

template <class T>
RaggedArray<T>::RaggedArray(std::size_t rows, std::span<const std::pair<u32, T>> elements) : _offsets(rows + 1) {
  for (const auto &[row, _] : elements) {
    if (row >= rows) throw std::out_of_range("RaggedArray: the row of an element is out of range");
    ++_offsets[row];
  }
  // Turn each row's length into the end of the row.
  std::partial_sum(_offsets.begin(), _offsets.end(), _offsets.begin());
  _elements.resize(elements.size());
  // Fill _elements backwards to keep the order of the pairs and leave each offset at the start of its row.
  for (const auto &[row, element] : elements | std::views::reverse) _elements[--_offsets[row]] = element;
}

template <class T> std::span<const T> RaggedArray<T>::operator[](u32 row) const {
  if (row >= size()) throw std::out_of_range("RaggedArray: a row is out of range");
  const u32 begin = _offsets[row], end = _offsets[row + 1];
  return std::span(_elements).subspan(begin, end - begin);
}

} // namespace pepp::bts
