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

#include "core/langs/c/ident_table.hpp"
#include <array>
#include <span>

namespace pepp::tc::c {
namespace {

// Spelled in the order of ReservedIdent.
constexpr std::array<std::string_view, static_cast<std::size_t>(ReservedIdent::Count)> reserved_spellings = {
    "defined", "__VA_ARGS__", "__VA_OPT__", "_Pragma"};

} // namespace

IdentTable::IdentTable(bts::ObjectArena &arena) : _arena(arena) { reset(); }

u32 IdentTable::intern(std::string_view spelling) {
  if (const auto it = _ids.find(spelling); it != _ids.end()) return it->second;
  const auto copy = _arena.copy_array(std::span<const char>(spelling.data(), spelling.size()));
  const std::string_view stored(copy.data(), copy.size());
  const u32 id = static_cast<u32>(_spellings.size());
  _spellings.push_back(stored);
  _ids.emplace(stored, id);
  return id;
}

std::optional<u32> IdentTable::find(std::string_view spelling) const {
  if (const auto it = _ids.find(spelling); it != _ids.end()) return it->second;
  return std::nullopt;
}

std::string_view IdentTable::spelling(u32 id) const { return _spellings[id]; }

void IdentTable::reset() {
  _ids.clear();
  _spellings.clear();
  for (const auto reserved : reserved_spellings) intern(reserved);
}

} // namespace pepp::tc::c
