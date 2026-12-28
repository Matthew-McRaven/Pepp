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
#include "core/langs/asmb/loc_directives.hpp"
#include <iterator>

namespace pepp::tc::asmb {

bool LocDirectives::add_file(u32 number, support::SourceFileID file) {
  return _files.try_emplace(number, file).first->second == file;
}

support::SourceFileID LocDirectives::file(u32 number) const {
  const auto it = _files.find(number);
  return it == _files.end() ? support::SourceFileID{} : it->second;
}

void LocDirectives::add_loc(support::SourceFileID source, u32 first_line, support::PresumedLocation location) {
  _locations[source].insert_or_assign(first_line, location);
}

support::PresumedLocation LocDirectives::find(support::SourceFileID source, u32 line) const {
  const auto locations = _locations.find(source);
  if (locations == _locations.end()) return {};
  const auto after = locations->second.upper_bound(line);
  return after == locations->second.begin() ? support::PresumedLocation{} : std::prev(after)->second;
}

} // namespace pepp::tc::asmb
