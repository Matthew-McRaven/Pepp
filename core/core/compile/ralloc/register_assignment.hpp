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
#include <functional>
#include <span>
#include <vector>
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/compile/ralloc/instruction_cfg.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::ralloc {

// A register of the target, numbered from one. Zero means memory.
using RegisterID = pepp::OpaqueHandle<struct RegisterTag, u8>;

// A register allocation for the temporaries of a function.
struct RegisterAssignment {
  // Indexed by TmpID.
  std::vector<RegisterID> registers;
  float cost = 0;
  // True only if assign_registers() dropped no assignment to meet its limit. No usable assignment then costs less.
  bool optimal = false;
};

// The default limit on the assignments kept at each node, as in SDCC.
inline constexpr std::size_t default_max_assignments = 3000;

// Returns the assignment with the lowest total cost over the vertices among the candidates it keeps. Places conflicting
// variables in different registers or in memory, and keeps temporaries without a variable in memory.
//
// Keeps up to the given number of assignments at each node of the tree decomposition, or one more than the number of
// registers if that is larger. A lower limit makes the search faster but may miss the cheapest assignment.
//
// Callers must pass a cost function returning infinity for assignments unusable by the target, and a finite cost when
// every variable alive at the vertex is in memory. Its result must depend only on the registers of those variables.
// Throws std::logic_error if no assignment has a finite cost.
RegisterAssignment assign_registers(const ssa::Function &fn, const InstructionCFG &cfg, const ConflictGraph &conflicts,
                                    u8 register_count,
                                    const std::function<float(u32 vertex, std::span<const RegisterID> registers)> &cost,
                                    std::size_t max_assignments = default_max_assignments);

} // namespace pepp::tc::ralloc
