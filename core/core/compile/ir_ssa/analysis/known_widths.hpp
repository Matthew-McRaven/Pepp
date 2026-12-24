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
#include "core/integers.h"

namespace pepp::tc::ssa {

// Upper bounds on the bits needed by an integer value. The defaults are exact for zero.
struct Widths {
  // The value, read as unsigned, is below 2^active_bits.
  u8 active_bits = 0;
  // Sign-extending this many low bits gives the value.
  u8 significant_bits = 1;

  bool operator==(const Widths &) const = default;
};

// Upper bounds on the widths of each integer temporary, after LLVM's ValueTracking. The bounds survive a rewrite
// preserving every value, and assume that every function extends narrow arguments and results as AbiParam requires.
class KnownWidths {
public:
  // The function must be in SSA form and outlive the widths.
  KnownWidths(const Function &fn, const ControlFlowGraph &cfg);
  // A temporary keeps the widths of its own class, and the passed class applies to any other operand.
  Widths resolve(Ref ref, ValueClass cls) const;

private:
  const Function &_fn;
  // Indexed by TmpID.
  std::vector<Widths> _widths;
};

} // namespace pepp::tc::ssa
