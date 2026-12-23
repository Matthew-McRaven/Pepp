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

#include "core/compile/backend/pep10/frame_layout.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/ds/graph/chaitin_coloring.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// Returns the size in bytes that an Alloc requests.
u32 alloc_size(const ssa::Function &fn, const ssa::Block &block, const ssa::Ins &ins, u32 max_align) {
  const auto size = ssa::integer_constant(fn, ins.args[0]);
  // Each execution of an Alloc needs new memory, so require the start block, which no jump can target.
  if (&block != fn.start()) throw std::logic_error("compute_frame_layout: an alloc is outside the start block");
  else if (!size || *size < 0) throw std::logic_error("compute_frame_layout: an alloc has no constant size");
  // Calls keep the stack pointer aligned only to max_align.
  else if (ins.op.alignment() > max_align)
    throw std::logic_error("compute_frame_layout: an alloc is aligned above max_align");
  else return static_cast<u32>(*size);
}

// Returns the layout of a call's aggregate result.
ssa::ObjectLayout result_layout(const ssa::Module &module, ssa::TypeID type, ssa::TmpID result,
                                const ssa::UseDefLists &use_defs) {
  const ssa::ObjectLayout layout = module.types.at(type.value).layout;
  // Code finds the memory by the temporary's BaseOffsets entry, which requires a single definition.
  if (use_defs.def_count(result) != 1)
    throw std::logic_error("compute_frame_layout: a call result has more than one definition");
  else if (layout.align > module.layout.max_align)
    throw std::logic_error("compute_frame_layout: a call result is aligned above max_align");
  else return layout;
}
} // namespace

FrameLayout compute_frame_layout(const ssa::Function &fn, const ssa::Module &module, const ssa::UseDefLists &use_defs,
                                 const ssa::BaseOffsets &base_offsets, const ralloc::InstructionCFG &cfg,
                                 const ssa::InstructionLiveness &liveness,
                                 const ralloc::RegisterAssignment &assignment) {
  const u32 max_align = module.layout.max_align;
  FrameLayout ret{std::vector<std::optional<u32>>(fn.tmps.size())};
  // Places the temporary's memory at the end of the frame, padded to the alignment.
  const auto place = [&](u32 tmp, u32 size, u32 align) {
    ret.size = bits::align_up(ret.size, align);
    ret.offsets[tmp] = ret.size;
    ret.size += size;
  };

  for (const ssa::Block *block : fn.blocks)
    for (const ssa::Ins &ins : block->ins)
      if (ins.op.op == ssa::Op::Alloc) place(ins.to.index, alloc_size(fn, *block, ins, max_align), ins.op.alignment());
      else if (ins.op.op == ssa::Op::Call && ins.to) {
        if (const ssa::TypeID type = fn.calls[ins.args[1].index].signature.result.aggregate) {
          const ssa::ObjectLayout layout = result_layout(module, type, ins.to.tmp_id(), use_defs);
          place(ins.to.index, layout.size, layout.align);
        }
      }

  const ArgumentLocations locations = locate_arguments(fn.signature, module);
  // Indexed by TmpID. Offsets from the stack pointer just before CALL, set for parameters passed on the stack.
  std::vector<std::optional<u32>> stack_offsets(fn.tmps.size());
  for (std::size_t i = 0; i < locations.arguments.size(); ++i)
    if (!locations.arguments[i].reg)
      stack_offsets[fn.start()->params.at(i).value] = locations.arguments[i].stack_offset;

  // Maps a size in bytes to its temporaries needing a slot.
  std::map<u32, std::vector<ssa::TmpID>> in_memory;
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const ssa::TmpID id{tmp};
    if (!stack_offsets[tmp] && !use_defs.uses(id).empty() && !assignment.registers[tmp] && !base_offsets.find(id))
      in_memory[ssa::size_of(fn.tmps[tmp].cls)].push_back(id);
  }
  // Give each color one slot, as LLVM's StackSlotColoring does. Equal slots pack without padding, since a size is a
  // multiple of its alignment.
  for (const auto &[size, tmps] : in_memory) {
    const std::vector<u32> colors = chaitin_coloring(ralloc::build_tmp_conflict_graph(fn, cfg, liveness, tmps));
    const u32 first_slot = bits::align_up(ret.size, std::min(size, max_align));
    for (std::size_t i = 0; i < tmps.size(); ++i) ret.offsets[tmps[i].value] = first_slot + colors[i] * size;
    ret.size = first_slot + (std::ranges::max(colors) + 1) * size;
  }
  ret.size = bits::align_up(ret.size, max_align);

  // Place the arguments last, since they are above the frame and need its final size.
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp)
    if (stack_offsets[tmp]) ret.offsets[tmp] = ret.size + return_address_bytes + *stack_offsets[tmp];
  return ret;
}

} // namespace pepp::tc::backend::pep10
