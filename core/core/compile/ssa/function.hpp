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
#include "core/compile/ssa/block.hpp"
#include "core/compile/ssa/constant.hpp"
#include "core/compile/ssa/linkage.hpp"
#include "core/compile/ssa/tmp.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"

namespace pepp::tc::ssa {

// A function of the IL. Allocate blocks and span contents from the arena, and intern strings in the Module.
struct Function {
  bts::ObjectArena arena;
  bts::StringID name;
  Linkage linkage = Linkage::Internal;
  Section section;
  bool vararg = false;
  // In layout order, the start block first.
  std::span<Block *> blocks;
  // Indexed by TmpID. Index 0 is unused.
  std::vector<Tmp> tmps{Tmp{}};
  // Indexed by ConID. Entries 0 and 1 are undef and zero_con.
  std::vector<Con> cons{Con{}, Con{i64{0}}};

  Block *start() const noexcept { return blocks.empty() ? nullptr : blocks.front(); }
};

} // namespace pepp::tc::ssa
