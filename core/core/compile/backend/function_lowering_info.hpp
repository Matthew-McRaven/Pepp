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

#include <functional>
#include <optional>
#include <vector>
#include "core/compile/backend/block_placement.hpp"
#include "core/compile/backend/equivalent_memory.hpp"
#include "core/compile/backend/indexed_address.hpp"
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/liveness.hpp"
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/predicate.hpp"
#include "core/compile/regalloc/instruction_cfg.hpp"
#include "core/compile/regalloc/instruction_liveness.hpp"
#include "core/integers.h"

namespace pepp::tc::backend {

// The analyses of one out-of-SSA function for frame layout and instruction selection. Changing the function invalidates
// them.
struct FunctionLoweringInfo {
  const tac::Function &fn;
  const tac::Module &module;
  const u8 register_size_in_bytes;
  const std::function<bool(tac::Predicate)> is_predicate_legal;
  const bool reorder_blocks = false;
  const tac::ControlFlowGraph cfg{fn};
  const tac::LoopInfo loops{fn, cfg};
  // The blocks in the order to place them. Register allocation needs Function::blocks in its original order.
  const std::vector<const tac::Block *> block_order =
      reorder_blocks ? rotate_loops(fn, loops, is_predicate_legal)
                     : std::vector<const tac::Block *>(fn.blocks.begin(), fn.blocks.end());
  const tac::UseDefLists use_defs{fn};
  const tac::BaseOffsets base_offsets{fn, cfg, use_defs};
  // Indexed by TmpID.
  const std::vector<std::optional<tac::IndexedAddress>> indexed_addresses =
      find_indexed_addresses(fn, base_offsets, use_defs);
  // Indexed by TmpID. The memory at this address replaces the spill slot of a temporary without a register.
  const std::vector<std::optional<tac::BaseOffset>> equivalent_memory =
      find_equivalent_memory(fn, base_offsets, use_defs, register_size_in_bytes);
  const regalloc::InstructionLiveness liveness{fn, tac::Liveness(fn, cfg)};
  const regalloc::InstructionCFG instruction_cfg = regalloc::build_instruction_cfg(fn);
};

} // namespace pepp::tc::backend
