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
#include <utility>
#include <vector>
#include "core/compile/ir_machine/attr/debug_scope.hpp"
#include "core/integers.h"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/math/geom/interval.hpp"

namespace pepp::core::symbol {
class Entry;
}

namespace pepp::tc::asmb {
namespace detail {
// The debugging information of one MachineFunction.
struct SizedFunction {
  // The first symbol declared in the function.
  const pepp::core::symbol::Entry *symbol;
  // In bytes.
  u64 size;
  bits::span<MachineIR *const> lines;
  bits::span<const std::optional<i32>> object_offsets;
  // In address order. Omits lines of unknown scope.
  std::vector<std::pair<support::DebugScopeID, pepp::core::Interval<u64>>> scopes;
};

// Returns each MachineFunction that declares a symbol.
std::vector<SizedFunction> sized_functions(bits::span<MachineIR *const> program, const AddressTable &addrs);
} // namespace detail

} // namespace pepp::tc::asmb
