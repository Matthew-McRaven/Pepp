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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#pragma once

#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class GlobalValueNumberingCounter : u32 {
  InstructionsMerged = first_pass_counter,
  CopiesReplaced,
  BlockParamsReplaced,
  InstructionsFolded,
  InstructionsSimplified,
  InstructionsReassociated,
  JumpsFolded,
  EqualitiesPropagated,
  Count,
};

inline constexpr auto global_value_numbering_counter_names = pass_counter_names<GlobalValueNumberingCounter>(
    "instructions_merged", "copies_replaced", "block_params_replaced", "instructions_folded", "instructions_simplified",
    "instructions_reassociated", "jumps_folded", "equalities_propagated");

// Redirects the uses of each copy, redundant block parameter, foldable instruction, and simplifiable or repeated
// unpinned instruction to one equal value, after QBE's gvn. Propagates branch facts, rewrites a sub of an integer
// constant as an add, reassociates constants, and folds brif and switch on known values, which may leave unreachable
// blocks. Callers must pass the module's layout, then run global_code_motion() to restore dominance.
void global_value_numbering(Function &fn, const c::DataLayout &layout, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
