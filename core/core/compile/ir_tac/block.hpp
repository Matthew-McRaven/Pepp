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

#include <algorithm>
#include <vector>
#include "core/compile/ir_tac/ins.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/terminator.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

struct Block {
  bts::StringID name;
  // Index in Function::blocks.
  u32 id = 0;
  // Each predecessor's terminator assigns its arguments to these temporaries, in order.
  std::vector<TmpID> params;
  std::vector<Ins> ins;
  Terminator terminator;
};

inline bool has_only_nops(const Block &block) {
  return std::ranges::all_of(block.ins, [](const Ins &ins) { return ins.op.opcode == Opcode::Nop; });
}

// The point where an instruction or terminator starts. Inserting or erasing an earlier instruction of the block
// invalidates it, but overwriting one with nop does not.
struct ProgramPoint {
  const Block *block = nullptr;
  // An index into block->ins. The terminator has the index block->ins.size().
  u32 index = 0;

  // Returns null for a terminator.
  const Ins *ins() const { return index < block->ins.size() ? &block->ins[index] : nullptr; }
  SourceLocationID location() const { return ins() ? ins()->location() : block->terminator.location; }
  bool operator==(const ProgramPoint &) const = default;
};

} // namespace pepp::tc::tac
