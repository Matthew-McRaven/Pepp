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
#include "core/langs/c/line_table.hpp"
#include <algorithm>

namespace pepp::tc::c {
void LineTable::clear() { _entries.clear(); }

void LineTable::add(support::SourceFileID file, u32 first_line, i64 delta, support::SourceFileID display_file) {
  if (const Entry *previous = display_file ? nullptr : find(file, first_line)) display_file = previous->display_file;
  auto &entries = _entries[file.value];
  const auto at = std::ranges::lower_bound(entries, first_line, {}, &Entry::first_line);
  const Entry entry{first_line, delta, display_file};
  if (at != entries.end() && at->first_line == first_line) *at = entry;
  else entries.insert(at, entry);
}

const LineTable::Entry *LineTable::find(support::SourceFileID file, u32 line) const {
  const auto it = _entries.find(file.value);
  if (it == _entries.end()) return nullptr;
  const auto after = std::ranges::upper_bound(it->second, line, {}, &Entry::first_line);
  return after == it->second.begin() ? nullptr : &*(after - 1);
}

u32 LineTable::line_of(support::SourceFileID file, u32 line) const {
  const Entry *entry = find(file, line);
  return entry ? static_cast<u32>(line + entry->delta) : line;
}

support::SourceFileID LineTable::file_of(support::SourceFileID file, u32 line) const {
  const Entry *entry = find(file, line);
  return entry && entry->display_file ? entry->display_file : file;
}

} // namespace pepp::tc::c
