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
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {
namespace {

// Returns the outermost origin of a token, or the token itself if no expansion produced it.
const Token &root_of(const Token &tok) {
  const Token *root = &tok;
  while (root->origin) root = root->origin;
  return *root;
}

} // namespace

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

u32 LineTable::line_of(const Token &tok) const {
  const Token &root = root_of(tok);
  const Entry *entry = find(root.location.file, root.line);
  return entry ? static_cast<u32>(root.line + entry->delta) : root.line;
}

support::SourceFileID LineTable::file_of(const Token &tok) const {
  const Token &root = root_of(tok);
  const Entry *entry = find(root.location.file, root.line);
  return entry && entry->display_file ? entry->display_file : root.location.file;
}

} // namespace pepp::tc::c
