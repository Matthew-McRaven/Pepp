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
#include "core/compile/conditional_stack.hpp"
#include <algorithm>

namespace pepp::tc {

void ConditionalStack::on_if(bool holds) {
  _levels.emplace_back(Level{.matched_any = holds, .matched_this = holds, .matched_else = false});
}

std::expected<void, ConditionalStack::Error> ConditionalStack::on_elseif(const std::function<bool()> &test) {
  if (_levels.empty() || _levels.back().matched_else) return std::unexpected(Error::UnmatchedElseif);
  auto &top = _levels.back();
  if (top.matched_any) top.matched_this = false;
  else top.matched_any = top.matched_this = test();
  return {};
}

std::expected<void, ConditionalStack::Error> ConditionalStack::on_else() {
  if (_levels.empty()) return std::unexpected(Error::UnmatchedElse);
  auto &top = _levels.back();
  if (top.matched_else) return std::unexpected(Error::MultipleElse);
  top.matched_this = !top.matched_any;
  top.matched_any = top.matched_else = true;
  return {};
}

std::expected<void, ConditionalStack::Error> ConditionalStack::on_endif() {
  if (_levels.empty()) return std::unexpected(Error::UnmatchedEndif);
  _levels.pop_back();
  return {};
}

bool ConditionalStack::skipping() const {
  return std::ranges::any_of(_levels, [](const Level &level) { return !level.matched_this; });
}

void ConditionalStack::open_skipped() {
  _levels.emplace_back(Level{.matched_any = false, .matched_this = false, .matched_else = false});
}

bool ConditionalStack::can_take_branch_at(std::size_t depth) const {
  return !_levels.empty() && depth == _levels.size() && !_levels.back().matched_any;
}

} // namespace pepp::tc
