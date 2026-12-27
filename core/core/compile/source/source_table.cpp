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

#include "core/compile/source/source_table.hpp"
#include <utility>

pepp::tc::support::SourceFileID pepp::tc::support::SourceFileTable::find_or_add(std::string name) {
  if (auto id = find(name)) return id;
  _files.push_back({name, nullptr});
  const SourceFileID id(static_cast<u32>(_files.size()));
  _by_name.emplace(std::move(name), id);
  return id;
}
pepp::tc::support::SourceFileID
pepp::tc::support::SourceFileTable::find_or_add(std::string name, std::shared_ptr<const std::string> text) {
  const auto id = find_or_add(std::move(name));
  set_contents(id, std::move(text));
  return id;
}
bool pepp::tc::support::SourceFileTable::set_contents(SourceFileID id, std::string_view text) {
  return set_contents(id, std::make_shared<const std::string>(text));
}
bool pepp::tc::support::SourceFileTable::set_contents(SourceFileID id, std::shared_ptr<const std::string> text) {
  auto &file = at(id);
  if (file.contents) return false;
  file.contents = std::move(text);
  return true;
}
bool pepp::tc::support::SourceFileTable::has_contents(SourceFileID id) const { return at(id).contents != nullptr; }
pepp::tc::support::SourceFileID pepp::tc::support::SourceFileTable::find(std::string_view name) const {
  if (auto it = _by_name.find(name); it != _by_name.end()) return it->second;
  return {};
}

std::string_view pepp::tc::support::SourceFileTable::name(SourceFileID id) const { return at(id).name; }

bool pepp::tc::support::SourceFileTable::contains(SourceFileID id) const { return id && id.value <= _files.size(); }

std::string_view pepp::tc::support::SourceFileTable::contents(SourceFileID id) const {
  const auto &text = at(id).contents;
  return text ? std::string_view(*text) : std::string_view();
}

std::size_t pepp::tc::support::SourceFileTable::size() const { return _files.size(); }

const pepp::tc::support::SourceFileTable::File &pepp::tc::support::SourceFileTable::at(SourceFileID id) const {
  return _files.at(id.value - 1);
}

pepp::tc::support::SourceFileTable::File &pepp::tc::support::SourceFileTable::at(SourceFileID id) {
  return _files.at(id.value - 1);
}
