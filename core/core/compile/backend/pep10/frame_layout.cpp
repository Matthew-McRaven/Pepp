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
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// CALL pushes the return address between the arguments and the frame.
constexpr u32 return_address_bytes = 2;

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
} // namespace

FrameLayout compute_frame_layout(const ssa::Function &fn, const ssa::Module &module, const ssa::UseDefLists &use_defs,
                                 const ssa::BaseOffsets &base_offsets, const ralloc::RegisterAssignment &assignment) {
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

  const ArgumentLocations locations = locate_arguments(fn.signature, module);
  // Indexed by TmpID. Offsets from the stack pointer just before CALL, set for parameters passed on the stack.
  std::vector<std::optional<u32>> stack_offsets(fn.tmps.size());
  for (std::size_t i = 0; i < locations.arguments.size(); ++i)
    if (!locations.arguments[i].reg)
      stack_offsets[fn.start()->params.at(i).value] = locations.arguments[i].stack_offset;

  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const ssa::TmpID id{tmp};
    if (!stack_offsets[tmp] && !use_defs.uses(id).empty() && !assignment.registers[tmp] && !base_offsets.find(id)) {
      const u32 size = ssa::size_of(fn.tmps[tmp].cls);
      place(tmp, size, std::min(size, max_align));
    }
  }
  ret.size = bits::align_up(ret.size, max_align);

  // Place the arguments last, since they are above the frame and need its final size.
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp)
    if (stack_offsets[tmp]) ret.offsets[tmp] = ret.size + return_address_bytes + *stack_offsets[tmp];
  return ret;
}

} // namespace pepp::tc::backend::pep10
