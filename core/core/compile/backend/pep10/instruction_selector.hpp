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

#include <span>
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Defines a symbol in the context's symbol table for each function of the module. Callers must call it before
// selecting, since a body may call a function defined later.
void define_function_symbols(AsmbContext &ctx, const ssa::Module &module);

// The data that instruction selection reads for one TAC function. Callers must build every member from the function's
// current state.
struct FunctionLoweringInfo {
  const ssa::Function &fn;
  const ssa::Module &module;
  // Selection reads only the size, so a trial may pass a provisional frame.
  const FrameLayout &frame;
  // Selection reads the registers at each call.
  const ralloc::RegisterAssignment &assignment;
  // The labels that create_slot_labels() returns, indexed by TmpID. A null label marks a temporary without memory.
  std::span<core::symbol::Entry *const> labels;
  const ssa::BaseOffsets &base_offsets;
  const ssa::InstructionLiveness &liveness;
};

// The location of a Ref's value.
struct ValueLocation {
  // Null for an immediate or a stack slot.
  ralloc::RegisterID reg;
  pep::AddrMode mode = pep::AddrMode::INVALID;
  Operand operand = {};
};

// A selector of Pep/10 instructions for one TAC function.
class InstructionSelector {
public:
  // Callers must pass a function in TAC form and a streamer on a context given to define_function_symbols().
  InstructionSelector(const FunctionLoweringInfo &info, Streamer<PepInstruction> &streamer);

  // Places the function's label and code. Throws std::runtime_error for an unsupported result type, instruction, jump
  // or operand.
  void select_function();
  // Returns the size of the code selected for an instruction or jump, and leaves the context's lines unchanged. Callers
  // may change the assignment between calls. Throws std::runtime_error as select_function() does.
  u32 size_in_bytes(ssa::InsSite site);

private:
  // A register to compute in.
  struct ScratchRegister {
    ralloc::RegisterID reg;
    // True if the caller must pop the register afterward.
    bool pushed = false;
  };

  // Reserves the frame, then copies each incoming argument to its parameter's register or slot.
  void place_prologue();
  // Places the code of an instruction or jump.
  void select(ssa::InsSite site);
  void select(const ssa::Jump &jump);
  // Computes the instruction's result in one register, reading the right operand from memory or as an immediate.
  void select_arithmetic(const ssa::Ins &ins, ssa::InsSite site);

  // Returns an immediate 0 for undef.
  ValueLocation location_of(ssa::Ref ref) const;
  ValueLocation slot_location(ssa::TmpID tmp) const;
  // Returns the register of the first operand that has one and dies at the site, or else the null ID.
  ralloc::RegisterID dying_register(std::span<const ssa::Ref> operands, ssa::InsSite site) const;
  // Returns a register holding no value live after the site. If A and X both hold live values, pushes A and returns it,
  // and the caller must pop it.
  ScratchRegister scavenge_register(ssa::InsSite site);

  void load(ssa::Ref ref, ralloc::RegisterID reg);
  // Preserves the registers live after the site.
  void store(ssa::Ref ref, ssa::TmpID to, ssa::InsSite site);
  void copy_register(ralloc::RegisterID from, ralloc::RegisterID to);
  void push(ralloc::RegisterID reg);
  void pop(ralloc::RegisterID reg);
  void drop_word();
  void place(const pep::InstructionDefinition &row, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});

  FunctionLoweringInfo _info;
  Streamer<PepInstruction> &_streamer;
  // The bytes pushed below the frame. slot_location() adds them to each slot's offset.
  u32 _pushed = 0;
};

} // namespace pepp::tc::backend::pep10
