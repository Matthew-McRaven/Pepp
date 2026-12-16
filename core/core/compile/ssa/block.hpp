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
#include "core/compile/ssa/ins.hpp"
#include "core/compile/ssa/jump.hpp"
#include "core/compile/ssa/ref.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// A basic block of a function.
struct Block {
  bts::StringID name;
  // Index in Function::blocks.
  u32 id = 0;
  // A jump to the block assigns its arguments to these temporaries, in order.
  std::span<TmpID> params;
  std::span<Ins> ins;
  Jump jump;
  // Empty until predecessors are computed.
  std::span<Block *> preds;
};

} // namespace pepp::tc::ssa
