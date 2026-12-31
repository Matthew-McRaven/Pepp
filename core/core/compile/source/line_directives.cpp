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
#include "core/compile/source/line_directives.hpp"
#include <algorithm>

namespace pepp::tc::support {
void LineDirectives::clear() { _entries.clear(); }

void LineDirectives::add(SourceFileID file, u32 first_line, PresumedLocation location) {
  if (const Entry *previous = location.file ? nullptr : find(file, first_line)) location.file = previous->location.file;
  auto &entries = _entries[file];
  const auto at = std::ranges::lower_bound(entries, first_line, {}, &Entry::first_line);
  const Entry entry{first_line, location};
  if (at != entries.end() && at->first_line == first_line) *at = entry;
  else entries.insert(at, entry);
}

const LineDirectives::Entry *LineDirectives::find(SourceFileID file, u32 line) const {
  const auto it = _entries.find(file);
  if (it == _entries.end()) return nullptr;
  const auto after = std::ranges::upper_bound(it->second, line, {}, &Entry::first_line);
  return after == it->second.begin() ? nullptr : &*(after - 1);
}

PresumedLocation LineDirectives::presumed_location(SourceFileID file, u32 line) const {
  const Entry *entry = find(file, line);
  if (!entry) return {file, line};
  const auto &[first_line, location] = *entry;
  return {location.file ? location.file : file, location.line + (line - first_line)};
}

} // namespace pepp::tc::support
