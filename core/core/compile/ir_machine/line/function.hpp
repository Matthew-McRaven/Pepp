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
#include <span>
#include <type_traits>
#include "core/compile/ir_machine/line/base.hpp"
#include "core/integers.h"

namespace pepp::tc {
// The lines of one compiled function. Assembly parsers never create a MachineFunction.
struct MachineFunction : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::MachineFunction);
  explicit MachineFunction(std::span<MachineIR *const> lines);
  int type() const override;
  std::span<MachineIR *const> children() const override;
  std::span<MachineIR *const> lines;
  // Indexed by TmpID. Offsets from the canonical frame address (DWARF 5 Section 6.4), or nullopt if not in memory.
  std::span<const std::optional<i32>> object_offsets;
};
static_assert(std::is_trivially_destructible_v<MachineFunction>);
} // namespace pepp::tc
