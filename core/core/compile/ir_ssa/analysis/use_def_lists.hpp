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

#include <span>
#include <vector>
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// Where a temporary is read.
enum class UseKind : u8 {
  // An operand of an instruction, or an argument of its call site.
  Ins,
  // An argument passed by a jump to a target.
  JumpArgument,
  // The condition or compared operands of a Brif, or the value of a Ret or Switch.
  Jump,
};

// One read of a temporary.
struct Use {
  UseKind kind = UseKind::Ins;
  // For a jump argument, the site is the predecessor's jump.
  InsSite site;

  bool operator==(const Use &) const = default;
};

// The definitions and uses of each temporary of a function. Each block defines its parameters at the head. Adding or
// removing a block, or changing instructions, parameters or a jump, invalidates the lists.
class UseDefLists {
public:
  explicit UseDefLists(const Function &fn);

  u32 def_count(TmpID tmp) const;
  // Returns the block of the last definition in layout order, or null if there is none.
  const Block *def_block(TmpID tmp) const;
  // Returns the instruction that last defines the temporary, or null if the last definition is a block parameter or
  // none exists.
  const Ins *def_ins(TmpID tmp) const;
  // Returns one Use for each read, in layout order.
  std::span<const Use> uses(TmpID tmp) const;

  bool operator==(const UseDefLists &) const = default;

private:
  struct DefInfo {
    u32 count = 0;
    const Block *block = nullptr;
    const Ins *ins = nullptr;

    bool operator==(const DefInfo &) const = default;
  };

  // Indexed by TmpID.
  std::vector<DefInfo> _defs;
  // Indexed by TmpID.
  VecGraph<Use> _uses;
};

} // namespace pepp::tc::ssa
