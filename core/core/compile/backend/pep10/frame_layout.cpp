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
#include <stdexcept>
#include <utility>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/ds/graph/chaitin_coloring.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
u32 alloc_size(const ssa::Function &fn, const ssa::Ins &ins, u32 max_align) {
  // Calls keep the stack pointer aligned only to max_align.
  if (ins.op.alignment() > max_align)
    throw std::logic_error("compute_frame_layout: an alloc is aligned above max_align");
  else return static_cast<u32>(ssa::integer_constant(fn, ins.args[0]).value());
}

ObjectLayout result_layout(const ssa::Module &module, ssa::TypeID type, ssa::TmpID result,
                           const ssa::UseDefLists &use_defs) {
  const ObjectLayout layout = module.types.at(type.value).layout;
  // Code finds the memory by the temporary's BaseOffsets entry, which requires a single definition.
  if (use_defs.def_count(result) != 1)
    throw std::logic_error("compute_frame_layout: a call result has more than one definition");
  else if (layout.align > module.layout.max_align)
    throw std::logic_error("compute_frame_layout: a call result is aligned above max_align");
  else return layout;
}
} // namespace

FrameLayout compute_frame_layout(const FunctionLoweringInfo &info, const ralloc::RegisterAssignment &assignment) {
  const ssa::Function &fn = info.fn;
  const ssa::Module &module = info.module;
  const u32 max_align = module.layout.max_align;
  FrameLayout ret{std::vector<std::optional<u32>>(fn.tmps.size())};
  const auto place = [&](u32 tmp, u32 size, u32 align) {
    ret.size = bits::align_up(ret.size, align);
    ret.offsets[tmp] = ret.size;
    ret.size += size;
  };

  for (const ssa::Block *block : fn.blocks)
    for (const ssa::Ins &ins : block->ins)
      if (ins.op.op == ssa::Op::Alloc) place(ins.to.index, alloc_size(fn, ins, max_align), ins.op.alignment());
      else if (ins.op.op == ssa::Op::Call && ins.to) {
        if (const ssa::TypeID type = ssa::call_site(fn, ins).signature.result.aggregate) {
          const ObjectLayout layout = result_layout(module, type, ins.to.tmp_id(), info.use_defs);
          place(ins.to.index, layout.size, layout.align);
        }
      }

  const ArgumentLocations locations = locate_arguments(fn.signature, module);
  // Indexed by TmpID. Offsets from the stack pointer just before CALL, set for parameters passed on the stack.
  std::vector<std::optional<u32>> stack_offsets(fn.tmps.size());
  for (std::size_t i = 0; i < locations.arguments.size(); ++i)
    if (!locations.arguments[i].reg)
      stack_offsets[fn.start()->params.at(i).value] = locations.arguments[i].stack_offset;

  // The temporaries needing a slot, grouped by size in bytes from the smallest.
  std::vector<std::pair<u32, std::vector<ssa::TmpID>>> in_memory;
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const ssa::TmpID id{tmp};
    if (!stack_offsets[tmp] && !info.use_defs.uses(id).empty() && !assignment.registers[tmp] &&
        !info.base_offsets.find(id) && !info.equivalent_memory[tmp]) {
      const u32 size = ssa::size_of(fn.tmps[tmp].cls);
      auto group = std::ranges::lower_bound(in_memory, size, {}, [](const auto &entry) { return entry.first; });
      if (group == in_memory.end() || group->first != size) group = in_memory.insert(group, {size, {}});
      group->second.push_back(id);
    }
  }
  // Give each color one slot, as LLVM's StackSlotColoring does. Temporaries of different sizes never share one, since
  // selection may store one word of a result before it reads the next word of an operand. Equal slots pack without
  // padding, since a size is a multiple of its alignment.
  for (const auto &[size, tmps] : in_memory) {
    const std::vector<u32> colors =
        bts::chaitin_coloring(ralloc::build_tmp_conflict_graph(fn, info.instruction_cfg, info.liveness, tmps),
                              ralloc::find_copy_hints(fn, info.loops, tmps));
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
