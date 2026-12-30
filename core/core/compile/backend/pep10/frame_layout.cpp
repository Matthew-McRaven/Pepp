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
#include <fmt/format.h>
#include <stdexcept>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/stack_slot_coloring.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
u32 alloc_size(const tac::Function &fn, const tac::Ins &ins, u32 max_align) {
  // Calls keep the stack pointer aligned only to max_align.
  if (ins.op.alignment() > max_align) throw std::logic_error("alloc_size: an alloc is aligned above max_align");
  else return static_cast<u32>(tac::integer_constant(fn, ins.args[0]).value());
}

ObjectLayout result_layout(const tac::Module &module, tac::TypeID type, tac::TmpID result,
                           const tac::UseDefLists &use_defs) {
  const ObjectLayout layout = module.types.at(type.value).layout;
  // Code finds the memory by the temporary's BaseOffsets entry, which requires a single definition.
  if (use_defs.def_count(result) != 1)
    throw std::logic_error("compute_frame_layout: a call result has more than one definition");
  else if (layout.align > module.subtarget.layout.max_align)
    throw std::logic_error("compute_frame_layout: a call result is aligned above max_align");
  else return layout;
}
} // namespace

FrameLayout compute_frame_layout(const FunctionLoweringInfo &info, const regalloc::RegisterAssignment &assignment) {
  const tac::Function &fn = info.fn;
  const tac::Module &module = info.module;
  const u32 max_align = module.subtarget.layout.max_align;
  FrameLayout ret{std::vector<std::optional<u32>>(fn.tmps.size())};
  const auto place = [&](u32 tmp, u32 size, u32 align) {
    ret.size = bits::align_up(ret.size, align);
    ret.offsets[tmp] = ret.size;
    ret.size += size;
  };

  for (const tac::Block *block : fn.blocks)
    for (const tac::Ins &ins : block->ins)
      if (ins.op.opcode == tac::Opcode::Alloc) place(ins.to.index, alloc_size(fn, ins, max_align), ins.op.alignment());
      else if (ins.op.opcode == tac::Opcode::Call && ins.to) {
        if (const tac::TypeID type = tac::call_site(fn, ins).signature.result.aggregate) {
          const ObjectLayout layout = result_layout(module, type, ins.to.tmp_id(), info.use_defs);
          place(ins.to.index, layout.size, layout.align);
        }
      }

  const ArgumentLocations locations = locate_arguments(fn.signature, module);
  // Indexed by TmpID. Offsets from the stack pointer just before CALL, set for parameters passed on the stack.
  std::vector<std::optional<u32>> stack_offsets(fn.tmps.size());
  for (std::size_t i = 0; i < locations.arguments.size(); ++i)
    if (!locations.arguments[i].reg)
      stack_offsets[fn.entry()->params.at(i).value] = locations.arguments[i].stack_offset;

  std::vector<tac::TmpID> in_memory;
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const tac::TmpID id{tmp};
    if (!stack_offsets[tmp] && !info.use_defs.uses(id).empty() && !assignment.registers[tmp] &&
        !info.base_offsets.find(id) && !info.equivalent_memory[tmp])
      in_memory.push_back(id);
  }
  const std::vector<std::vector<tac::TmpID>> slot_groups =
      color_slots(fn, info.instruction_cfg, info.liveness, info.loops, in_memory);
  for (const std::vector<tac::TmpID> &group : slot_groups) {
    const u32 size = tac::size_of(fn.tmps[group.front().value].cls);
    const u32 offset = bits::align_up(ret.size, std::min(size, max_align));
    for (const tac::TmpID tmp : group) ret.offsets[tmp.value] = offset;
    ret.size = offset + size;
  }
  ret.size = bits::align_up(ret.size, max_align);

  // Place the arguments last, since they are above the frame and need its final size.
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp)
    if (stack_offsets[tmp]) ret.offsets[tmp] = ret.size + return_address_bytes + *stack_offsets[tmp];
  return ret;
}

u64 sum_alloc_sizes(const tac::Function &fn, const tac::Module &module) {
  u64 ret = 0;
  for (const tac::Block *block : fn.blocks)
    for (const tac::Ins &ins : block->ins)
      if (ins.op.opcode == tac::Opcode::Alloc) ret += alloc_size(fn, ins, module.subtarget.layout.max_align);
  return ret;
}

void check_stack_frame_size(u64 bytes) {
  constexpr auto limit = bits::mask(word_bytes);
  if (bytes > limit) throw std::runtime_error(fmt::format("stack frame size ({}) exceeds limit ({})", bytes, limit));
}

} // namespace pepp::tc::backend::pep10
