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
#include "core/compile/backend/riscv/frame_lowering.hpp"
#include <algorithm>
#include <vector>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;

// The psABI aligns sp to 16 bytes at every call.
constexpr u32 stack_alignment = 16;
// The largest aligned adjustment fitting one instruction, which keeps the saved registers within a 12-bit offset.
constexpr i64 max_first_adjustment = 2032;
constexpr Ref sp = register_ref(ABIReg::sp);

// The frame from sp upward holds call arguments, stack slots, saved registers, and unnamed argument registers.
struct FrameLayout {
  // In bytes.
  i64 size = 0;
  // The offset of each stack slot from sp, indexed by SlotID.
  std::vector<i64> slot_offsets;
  // Where the saved registers end, in bytes from sp on entry. Zero or negative.
  i64 saved_end = 0;
  // Saved from the highest address down.
  std::vector<Ref> saved_registers;
};

// Returns the bytes needed by the stack arguments of any one call.
i64 outgoing_argument_bytes(const Function &fn) {
  i64 ret = 0;
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (ins.op.opcode == Opcode::Store && base_of(fn, ins.args[1]) == sp) {
        const i64 offset = ins.args[1].kind == RefKind::Mem ? fn.mems[ins.args[1].index].offset : 0;
        ret = std::max(ret, offset + word_bytes);
      }
  return ret;
}

std::vector<Ref> find_saved_registers(const Function &fn) {
  RegisterSet written;
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (ins.op.opcode == Opcode::Call) written.insert(register_ref(ABIReg::ra).reg_id());
      else if (ins.to.kind == RefKind::Reg) written.insert(ins.to.reg_id());
  std::vector<Ref> ret;
  for (const ABIReg reg : callee_saved_registers)
    if (written.contains(register_ref(reg).reg_id())) ret.push_back(register_ref(reg));
  return ret;
}

FrameLayout compute_frame_layout(const Function &fn) {
  FrameLayout ret{.slot_offsets = std::vector<i64>(fn.stack_slots.size()), .saved_registers = find_saved_registers(fn)};
  for (const StackSlot &slot : fn.stack_slots)
    ret.saved_end = std::min<i64>(ret.saved_end, slot.entry_offset.value_or(0));
  u64 size = outgoing_argument_bytes(fn);
  if (!is_immediate(static_cast<i64>(size + max_spill_bytes) - 1))
    unsupported("a call with this many bytes of arguments on the stack");
  const auto add = [&](u64 bytes, u32 alignment) {
    const u64 offset = bits::align_up(size, alignment);
    if (bytes > bits::mask(word_bytes) / 2 || offset + bytes > bits::mask(word_bytes) / 2)
      unsupported("a stack frame of 2 GiB");
    size = offset + bytes;
    return static_cast<i64>(offset);
  };
  // spill() appends its slots, so iterate backward to place them lowest.
  for (std::size_t i = fn.stack_slots.size() - 1; i > 0; --i) {
    const StackSlot &slot = fn.stack_slots[i];
    if (slot.entry_offset) continue;
    if (slot.alignment > stack_alignment) unsupported("an object aligned to more than 16 bytes on the stack");
    ret.slot_offsets[i] = add(slot.size, slot.alignment);
  }
  add(word_bytes * ret.saved_registers.size() - ret.saved_end, word_bytes);
  add(0, stack_alignment);
  ret.size = static_cast<i64>(size);
  for (std::size_t i = 1; i < fn.stack_slots.size(); ++i)
    if (const auto offset = fn.stack_slots[i].entry_offset) ret.slot_offsets[i] = ret.size + *offset;
  return ret;
}

void replace_slots(Function &fn, const FrameLayout &frame) {
  const auto replaced = [&](Ref ref) {
    const Ref base = base_of(fn, ref);
    if (base.kind != RefKind::Slot) return ref;
    const i64 offset = ref.kind == RefKind::Mem ? fn.mems[ref.index].offset : 0;
    return fn.new_memory_operand(sp, frame.slot_offsets[base.index] + offset);
  };
  for (Block *block : fn.blocks)
    for (Ins &ins : block->ins)
      for (Ref &arg : ins.args) arg = replaced(arg);
}

void append_sp_adjustment(Function &fn, std::vector<Ins> &out, i64 bytes) {
  Ref amount = fn.get_con({bytes});
  if (bytes == 0) return;
  if (!is_immediate(bytes)) {
    out.push_back({Opcode::Copy, ValueClass::I32, scratch, {amount}});
    amount = scratch;
  }
  out.push_back({Opcode::Add, ValueClass::I32, sp, {sp, amount}});
}

// Moves sp by at most max_first_adjustment, saves the registers, and then makes room for the rest.
void insert_prologue(Function &fn, const FrameLayout &frame) {
  std::vector<Ins> code;
  const i64 first = std::min(frame.size, max_first_adjustment);
  append_sp_adjustment(fn, code, -first);
  i64 offset = first + frame.saved_end;
  for (const Ref reg : frame.saved_registers)
    code.push_back(
        {{Opcode::Store, word}, ValueClass::None, {}, {reg, fn.new_memory_operand(sp, offset -= word_bytes)}});
  append_sp_adjustment(fn, code, first - frame.size);
  fn.entry()->ins.insert(fn.entry()->ins.begin(), code.begin(), code.end());
}

void insert_epilogue(Function &fn, const FrameLayout &frame, Block &block) {
  const std::size_t body_size = block.ins.size();
  const i64 first = std::min(frame.size, max_first_adjustment);
  append_sp_adjustment(fn, block.ins, frame.size - first);
  i64 offset = first + frame.saved_end;
  for (const Ref reg : frame.saved_registers)
    block.ins.push_back({Opcode::Load, ValueClass::I32, reg, {fn.new_memory_operand(sp, offset -= word_bytes)}});
  append_sp_adjustment(fn, block.ins, first);
  // The epilogue is part of the return statement.
  for (std::size_t i = body_size; i < block.ins.size(); ++i) block.ins[i].set_location(block.terminator.location);
}
} // namespace

void lower_frame(Function &fn) {
  const FrameLayout frame = compute_frame_layout(fn);
  replace_slots(fn, frame);
  insert_prologue(fn, frame);
  for (Block *block : fn.blocks)
    if (block->terminator.op == TerminatorOp::Ret) insert_epilogue(fn, frame, *block);
}

} // namespace pepp::tc::backend::riscv
