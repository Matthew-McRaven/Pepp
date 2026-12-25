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
#include "core/compile/ir_ssa/analysis/known_widths.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/target/data_layout.hpp"

namespace pepp::tc::ssa {

// Callers must try folding before testing is_pinned(), which returns true for every division by -1, even one that
// cannot trap.
std::optional<Con> fold_instruction(const Function &fn, const Ins &ins);

// Sign-extends integer constants and rewrites x - c as x + -c. Callers must pass an unpinned instruction, since sign
// extension would make an i16 alloc size of 32768 negative.
void canonicalize_constants(Function &fn, Ins &ins, const DataLayout &layout);

// Returns an operand of an integer instruction if an identity, absorber, idempotence or the widths show the result
// equals it (e.g., x + 0), else null. Callers must pass widths which hold for the function.
Ref simplify_instruction(const Function &fn, const Ins &ins, const KnownWidths &widths);

} // namespace pepp::tc::ssa
