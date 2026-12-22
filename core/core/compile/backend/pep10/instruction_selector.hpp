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
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Defines a symbol in the context's symbol table for each function of the module. Callers must call it before
// selecting, since a body may call a function defined later.
void define_function_symbols(AsmbContext &ctx, const ssa::Module &module);

// A selector of Pep/10 instructions for one TAC function.
class InstructionSelector {
public:
  // Callers must pass a function in TAC form, its frame layout, and a streamer on a context given to
  // define_function_symbols().
  InstructionSelector(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                      Streamer<PepInstruction> &streamer);

  // Places the function's label and code. Throws std::runtime_error for an unsupported result type, instruction, jump
  // or returned value.
  void select_function();

private:
  void select(const ssa::Ins &ins);
  void select(const ssa::Jump &jump);
  void place(const pep::InstructionDefinition &row, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});

  const ssa::Function &_fn;
  const ssa::Module &_module;
  const FrameLayout &_frame;
  Streamer<PepInstruction> &_streamer;
};

} // namespace pepp::tc::backend::pep10
