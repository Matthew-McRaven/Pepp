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

#include <cstddef>
#include <expected>
#include <vector>

namespace pepp::tc {

// Track the nesting of conditional directives, such as .IF or #if
class ConditionalStack {
public:
  enum class Error { UnmatchedElseif, UnmatchedElse, MultipleElse, UnmatchedEndif };
  // Open a group, taken if the condition holds.
  void on_if(bool holds);
  // Start the next group untaken. Returns true if no earlier group was taken, so the caller must test its condition.
  std::expected<bool, Error> on_elseif();
  // Take the innermost group. Throws std::logic_error if no group is open.
  void take_group();
  std::expected<void, Error> on_else();
  std::expected<void, Error> on_endif();

  // True while inside an untaken group. Skip its lines rather than parse them.
  bool skipping() const;
  std::size_t depth() const { return _levels.size(); }

private:
  struct Level {
    bool matched_any = false;  // A group at this level was taken, so no later group may be.
    bool matched_this = false;
    bool matched_else = false; // An else was seen, so no further group may follow.
  };
  std::vector<Level> _levels;
};

} // namespace pepp::tc
