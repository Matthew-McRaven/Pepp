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

#include <optional>
#include "core/compile/ir_ssa/function.hpp"
#include "core/langs/c/data_layout.hpp"

// The names follow LLVM's ConstantFoldInstruction, InstCombine's canonicalization and InstructionSimplify.
namespace pepp::tc::ssa {

// Returns the constant to which the instruction folds, or nullopt. Callers must try folding before testing is_pinned(),
// which returns true for every division by -1, including one that cannot trap.
std::optional<Con> fold_instruction(const Function &fn, const Ins &ins);

// Sign-extends the instruction's integer constants, then rewrites x - c as x + -c for an integer c. Callers must pass
// an unpinned instruction, since sign extension would make an i16 alloc size of 32768 negative.
void canonicalize_constants(Function &fn, Ins &ins, const c::DataLayout &layout);

// Returns the first operand if OpInfo::identity or OpInfo::idempotent reduces an integer instruction to that operand
// (e.g., x + 0 or x & x). Otherwise returns null.
Ref simplify_instruction(const Function &fn, const Ins &ins);

} // namespace pepp::tc::ssa
