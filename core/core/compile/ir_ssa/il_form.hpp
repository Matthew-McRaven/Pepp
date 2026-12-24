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
  // Verified IL that may assign a temporary more than once.
  General,
  SSA,
  SSADominanceBroken,
  // Three-address code. Only the start block has parameters, allocs are static, and temporaries may be reassigned.
  TAC,
  Count,
};

std::string_view il_form_name(IlForm form) noexcept;
std::optional<IlForm> find_il_form(std::string_view name) noexcept;

} // namespace pepp::tc::ssa
