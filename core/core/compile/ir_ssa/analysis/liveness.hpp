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

#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/dynamic_bitset.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// The number of live temporaries in each register class.
struct RegisterPressure {
  u32 integer = 0;
  u32 floating = 0;

  bool operator==(const RegisterPressure &) const = default;
};

// The temporaries live at the head and end of each block of a function, as bit sets indexed by TmpID. An unreachable
// block's sets are empty. Adding or removing a block, or changing instructions, parameters or a jump, invalidates the
// liveness.
class Liveness {
public:
  // Callers must build the graph from the function's current state.
  Liveness(const Function &fn, const ControlFlowGraph &cfg);

  // Includes the block's parameters, except unused ones.
  const DynamicBitset &live_in(const Block *block) const;
  // Includes the arguments of the jump. Excludes its return value, and excludes its condition unless also live into a
  // successor.
  const DynamicBitset &live_out(const Block *block) const;
  // Returns the maximum register pressure over the points of the block. Takes each class's maximum separately, so the
  // two may come from different points.
  RegisterPressure max_pressure(const Block *block) const;

  bool operator==(const Liveness &) const = default;

private:
  struct LivenessBlockInfo {
    DynamicBitset in;
    DynamicBitset out;
    RegisterPressure pressure;

    bool operator==(const LivenessBlockInfo &) const = default;
  };

  // Indexed by Block::id.
  std::vector<LivenessBlockInfo> _blocks;
};

} // namespace pepp::tc::ssa
