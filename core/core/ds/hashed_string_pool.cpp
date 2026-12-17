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

#include "core/ds/hashed_string_pool.hpp"
#include <span>
#include <stdexcept>

namespace pepp::bts {

HashedStringPool::HashedStringPool(ObjectArena &arena)
    : _arena(arena), _arena_generation(arena.generation()) {}

StringID HashedStringPool::intern(std::string_view text) {
  if (const auto id = find(text)) return id;
  // Copy the bytes so the caller can discard the input.
  const auto copy = _arena.copy_array(std::span<const char>(text.data(), text.size()));
  const std::string_view stored(copy.data(), copy.size());
  const StringID id{static_cast<u32>(_text.size() + 1)};
  _text.push_back(stored), _ids.emplace(stored, id);
  return id;
}

StringID HashedStringPool::find(std::string_view text) const {
  check_generation();
  if (const auto it = _ids.find(text); it != _ids.end()) return it->second;
  return {};
}

std::string_view HashedStringPool::text(StringID id) const {
  check_generation();
  return id && id.value <= _text.size() ? _text[id.value - 1] : std::string_view{};
}

void HashedStringPool::reset() {
  _ids.clear();
  _text.clear();
  _arena_generation = _arena.generation();
}

void HashedStringPool::check_generation() const {
  if (_arena_generation != _arena.generation())
    throw std::logic_error("Reset the string pool after resetting or releasing its arena");
}

} // namespace pepp::bts
