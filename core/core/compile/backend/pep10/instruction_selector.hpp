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
#include <vector>
#include "core/compile/backend/function_lowering_info.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/backend/pep10/machine_ir_builder.hpp"
#include "core/compile/backend/pep10/virt_reg_map.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

class InstructionSelector {
public:
  // Callers must pass a streamer on a define_symbols() context. Arguments must outlive the selector.
  InstructionSelector(const FunctionLoweringInfo &info, const FrameLayout &frame,
                      std::span<core::symbol::Entry *const> labels, asmb::Streamer<asmb_pep::Instruction> &streamer);

  // Appends the function's label and code. Callers must pass one register per TmpID. Throws std::runtime_error for a
  // non-default section or an unsupported instruction, terminator or operand.
  void select_function(std::span<const regalloc::RegisterID> registers);
  // Returns the maximum code size of an instruction or terminator. Appends nothing. Throws as select_function() does.
  u32 size_in_bytes(ssa::ProgramPoint point, std::span<const regalloc::RegisterID> registers);
  u32 prologue_size_in_bytes(std::span<const regalloc::RegisterID> registers);

private:
  // Sets the location of the lines appended next. Keeps the previous one if the ID has none in the context's files.
  void set_current_location(ssa::SourceLocationID id);
  // Reserves the frame and moves each argument to its parameter's register or slot.
  void append_prologue(const VirtRegMap &vrm);
  // Appends the code of an instruction or terminator. Preserves the registers live after it.
  void select(const VirtRegMap &vrm, ssa::ProgramPoint point);

  const FunctionLoweringInfo &_info;
  // A dry run reads only the frame's size. Callers must assign the final layout before select_function().
  const FrameLayout &_frame;
  // Indexed by TmpID. Null for a temporary that needs no slot even with every value in memory.
  std::span<core::symbol::Entry *const> _labels;
  // Indexed by Block::id. The next block to place, or null after the last.
  std::vector<const ssa::Block *> _next_blocks;
  MachineIRBuilder _builder;
};

} // namespace pepp::tc::backend::pep10
