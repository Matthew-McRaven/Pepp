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

#include "core/compile/backend/pep10/lower_function.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <span>
#include <stdexcept>
#include <vector>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/compile/ralloc/instruction_cfg.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// Rejects a stack frame with bytes that a 16-bit offset cannot reach.
void check_stack_frame_size(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame) {
  const u32 size = frame.size + return_address_bytes + locate_arguments(fn.signature, module).stack_bytes;
  constexpr auto limit = bits::mask(word_bytes);
  if (size > limit)
    throw std::runtime_error(fmt::format("@{}: stack frame size ({}) exceeds limit ({})", module.names.text(fn.name),
                                         size, limit));
}
} // namespace

ralloc::RegisterAssignment lower_function(const ssa::Function &fn, const ssa::Module &module,
                                          Streamer<PepInstruction> &streamer, std::size_t max_assignments) {
  const ssa::ControlFlowGraph cfg(fn);
  const ssa::UseDefLists use_defs(fn);
  const ssa::BaseOffsets base_offsets(fn, cfg, use_defs);
  const ssa::InstructionLiveness liveness(fn, ssa::Liveness(fn, cfg));
  const ralloc::InstructionCFG instruction_cfg = ralloc::build_instruction_cfg(fn);

  // The selector reads the frame and the assignment, which we replace after allocating. Start with every value in
  // memory, so that each temporary that allocation may keep in memory has a slot and a label.
  ralloc::RegisterAssignment assignment{std::vector<ralloc::RegisterID>(fn.tmps.size())};
  FrameLayout frame = compute_frame_layout(fn, module, use_defs, base_offsets, instruction_cfg, liveness, assignment);
  const std::vector<core::symbol::Entry *> labels = create_slot_labels(frame, streamer.context());
  InstructionSelector selector({.fn = fn,
                                .module = module,
                                .frame = frame,
                                .assignment = assignment,
                                .labels = labels,
                                .base_offsets = base_offsets,
                                .liveness = liveness},
                               streamer);

  const ralloc::ConflictGraph conflicts = ralloc::build_conflict_graph(fn, instruction_cfg, liveness, base_offsets);
  const ssa::LoopInfo loops(fn, cfg);
  // Weigh each instruction's size by an estimate of how often it runs, so that loop values get registers first.
  // Vertex 0 also pays for the prologue, since each parameter read before any write is alive on entry.
  const auto cost = [&](u32 vertex, std::span<const ralloc::RegisterID> registers) {
    std::ranges::copy(registers, assignment.registers.begin());
    const ssa::InsSite site = instruction_cfg.sites[vertex];
    const float prologue = vertex == 0 ? selector.prologue_size_in_bytes() : 0;
    return prologue + static_cast<float>(loops.loop_weight(site.block)) * selector.size_in_bytes(site);
  };
  assignment = ralloc::assign_registers(fn, instruction_cfg, conflicts, register_count, cost, max_assignments);
  frame = compute_frame_layout(fn, module, use_defs, base_offsets, instruction_cfg, liveness, assignment);
  check_stack_frame_size(fn, module, frame);

  if (!assignment.optimal) streamer.append_comment("Register assignment might be sub-optimal.");
  selector.select_function();
  append_slot_equates(fn, module, frame, labels, streamer);
  return assignment;
}

} // namespace pepp::tc::backend::pep10
