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

#include <optional>
#include <string_view>

namespace pepp::tc::ssa {

enum class IlForm {
  // A temporary may have several definitions.
  General,
  // Each used temporary has one definition, which dominates every reachable use.
  SSA,
  // Each used temporary has one definition, which need not dominate every use.
  SSADominanceBroken,
  // Three-address code. A temporary may have several definitions. Only the entry block has parameters and allocs, and
  // each alloc has a non-negative constant size.
  TAC,
  Count,
};

std::string_view il_form_name(IlForm form) noexcept;
std::optional<IlForm> find_il_form(std::string_view name) noexcept;

} // namespace pepp::tc::ssa
