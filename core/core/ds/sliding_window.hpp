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
#include <ranges>
#include <stdexcept>
#include <vector>

namespace pepp::bts {

// The newest values, up to a fixed capacity.
template <typename T> class SlidingWindow {
public:
  explicit SlidingWindow(std::size_t capacity) : _ring(capacity) {
    if (capacity == 0) throw std::invalid_argument("SlidingWindow: capacity must be at least 1");
  }

  std::size_t size() const noexcept { return _size; }

  void push(const T &value) {
    _ring[_next] = value;
    _next = (_next + 1) % _ring.size();
    _size = std::min(_size + 1, _ring.size());
  }

  void clear() noexcept { _size = 0; }

  // Returns a view, invalidated by the next push() or clear().
  auto newest_first() const {
    return std::views::iota(std::size_t{0}, _size) | std::views::transform([this](std::size_t age) -> decltype(auto) {
             return _ring[(_next + _ring.size() - 1 - age) % _ring.size()];
           });
  }

private:
  std::vector<T> _ring;
  std::size_t _next = 0;
  std::size_t _size = 0;
};

} // namespace pepp::bts
