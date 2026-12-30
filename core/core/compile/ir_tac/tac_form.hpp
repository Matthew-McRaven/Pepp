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

namespace pepp::tc::tac {

enum class TACForm {
  // A temporary may have several definitions.
  NonSSA,
  // Each used temporary has one definition, which dominates every use.
  SSA,
  // Each used temporary has one definition, which need not dominate every use.
  NonStrictSSA,
  // A temporary may have several definitions. Only the entry block has parameters and allocs, and each alloc has a
  // non-negative constant size.
  OutOfSSA,
  // SSA form of machine IL. A register may have several definitions, and the entry block has no parameters.
  MachineSSA,
  // A machine form without temporaries or block parameters.
  NoVRegs,
  Count,
};

// Returns true for a form allowing registers, stack slots and memory operands.
constexpr bool is_machine_form(TACForm form) noexcept {
  return form == TACForm::MachineSSA || form == TACForm::NoVRegs;
}

std::string_view to_string(TACForm form) noexcept;
std::optional<TACForm> find_tac_form(std::string_view name) noexcept;

} // namespace pepp::tc::tac
