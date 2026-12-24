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

#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"

inline pepp::tc::backend::pep10::FrameLayout frame_of(const pepp::tc::ssa::Function &fn,
                                                      const pepp::tc::ssa::Module &module,
                                                      const pepp::tc::ralloc::RegisterAssignment &assignment) {
  const pepp::tc::ssa::ControlFlowGraph cfg(fn);
  const pepp::tc::ssa::UseDefLists use_defs(fn);
  const pepp::tc::ssa::BaseOffsets base_offsets(fn, cfg, use_defs);
  const pepp::tc::ssa::InstructionLiveness liveness(fn, pepp::tc::ssa::Liveness(fn, cfg));
  return pepp::tc::backend::pep10::compute_frame_layout(
      fn, module, use_defs, base_offsets, pepp::tc::ralloc::build_instruction_cfg(fn), liveness, assignment);
}
