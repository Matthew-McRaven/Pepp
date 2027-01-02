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
#include <stdexcept>

namespace pepp::tc {

void ConditionalStack::on_if(bool holds) {
  _levels.emplace_back(Level{.matched_any = holds, .matched_this = holds, .matched_else = false});
}

std::expected<bool, ConditionalStack::Error> ConditionalStack::on_elseif() {
  if (_levels.empty() || _levels.back().matched_else) return std::unexpected(Error::UnmatchedElseif);
  auto &top = _levels.back();
  top.matched_this = false;
  return !top.matched_any;
}

void ConditionalStack::take_group() {
  if (_levels.empty()) throw std::logic_error("take_group: no group is open");
  _levels.back().matched_any = _levels.back().matched_this = true;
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

} // namespace pepp::tc
