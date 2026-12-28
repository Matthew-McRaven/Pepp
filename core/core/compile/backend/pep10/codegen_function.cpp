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

#include "core/compile/backend/pep10/codegen_function.hpp"
#include <fmt/format.h>
#include <span>
#include <stdexcept>
#include <vector>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/backend/pep10/target.hpp"
#include "core/compile/regalloc/conflict_graph.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// Rejects a stack frame with bytes that a 16-bit offset cannot reach.
void check_stack_frame_size(const tac::Function &fn, const tac::Module &module, const FrameLayout &frame) {
  const u32 size = frame.size + return_address_bytes + locate_arguments(fn.signature, module).stack_bytes;
  constexpr auto limit = bits::mask(word_bytes);
  if (size > limit) throw std::runtime_error(fmt::format("stack frame size ({}) exceeds limit ({})", size, limit));
}
} // namespace

regalloc::RegisterAssignment
codegen_function(const tac::Function &fn, const tac::Module &module, asmb::Streamer<asmb_pep::Instruction> &streamer,
                 const CodeGenOptions &options,
                 const std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> &slot_names) {
  using namespace bits;
  const bool reorder_blocks = any(options.optimizations & CodeGenOptimizations::ReorderBlocks);
  const FunctionLoweringInfo info{.fn = fn,
                                  .module = module,
                                  .register_size_in_bytes = word_bytes,
                                  .is_predicate_legal = is_predicate_legal,
                                  .reorder_blocks = reorder_blocks};

  // Start with every value in memory, so that each temporary that may spill has a slot and a label.
  const regalloc::RegisterAssignment all_in_memory{std::vector<regalloc::RegisterID>(fn.tmps.size())};
  FrameLayout frame = compute_frame_layout(info, all_in_memory);
  std::vector<core::symbol::Entry *> labels = create_slot_labels(frame, streamer.context());
  InstructionSelector selector(info, frame, labels, streamer);

  const regalloc::ConflictGraph conflicts = regalloc::build_conflict_graph(
      fn, info.instruction_cfg, info.liveness, info.base_offsets, info.use_defs, word_bytes);
  // Weigh each instruction's size by an estimate of how often it runs, so that loop values get registers first.
  // Vertex 0 also pays for the prologue, since each parameter read before any write is alive on entry.
  const auto cost = [&](u32 vertex, std::span<const regalloc::RegisterID> registers) {
    const tac::ProgramPoint point = info.instruction_cfg.points[vertex];
    const float prologue = vertex == 0 ? selector.prologue_size_in_bytes(registers) : 0;
    return prologue +
           static_cast<float>(info.loops.loop_weight(point.block)) * selector.size_in_bytes(point, registers);
  };
  const regalloc::RegisterAssignment assignment =
      regalloc::assign_registers(fn, info.instruction_cfg, conflicts, register_count, cost, options.max_assignments);
  frame = compute_frame_layout(info, assignment);
  check_stack_frame_size(fn, module, frame);
  replace_slot_labels(fn, module, frame, slot_names, labels, streamer.context());

  if (!assignment.optimal) streamer.append_comment("Register assignment might be sub-optimal.");
  selector.select_function(assignment.registers);
  streamer.set_current_location({});
  append_slot_equates(fn, module, frame, labels, streamer);
  return assignment;
}

} // namespace pepp::tc::backend::pep10
