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
#include <functional>
#include <vector>

namespace pepp::tc {

// The conditional groups open at the current position, such as .IF or #if.
class ConditionalStack {
public:
  enum class Error { UnmatchedElseif, UnmatchedElse, MultipleElse, UnmatchedEndif };
  // Open a group, taken if the condition holds.
  void on_if(bool holds);
  // Evaluate the test only if no earlier group was taken, so an untaken .ELSEIF or #elif need not be constant.
  std::expected<void, Error> on_elseif(const std::function<bool()> &test);
  std::expected<void, Error> on_else();
  std::expected<void, Error> on_endif();

  // True while inside an untaken group. Skip its lines rather than parse them.
  bool skipping() const;
  std::size_t depth() const { return _levels.size(); }

  // Open a group nested in a skipped group. Its branches are never taken, so call this only while skipping.
  void open_skipped();
  // Returns true if a later .ELSEIF or .ELSE at the given depth may still be taken.
  bool can_take_branch_at(std::size_t depth) const;

private:
  struct Level {
    bool matched_any = false;  // A group at this level was taken, so no later group may be.
    bool matched_this = false;
    bool matched_else = false; // An else was seen, so no further group may follow.
  };
  std::vector<Level> _levels;
};

} // namespace pepp::tc
