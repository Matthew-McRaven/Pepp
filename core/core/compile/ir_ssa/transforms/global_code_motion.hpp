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

#include <string_view>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class GlobalCodeMotionCounter : u32 {
  InstructionsMoved = first_pass_counter,
  InstructionsRemoved,
  BlockParamsRemoved,
  Count,
};

// Returns the name of a GlobalCodeMotionCounter, or an empty view for any other index.
std::string_view global_code_motion_counter_name(u32 index) noexcept;

// Moves each instruction to the block chosen by GlobalSchedule, then orders the instructions of each block so that
// every definition precedes its uses. These moves include loop-invariant code motion (LICM). Removes nops, unreachable
// blocks, unused instructions, and unused block parameters with their arguments. Pinned instructions (e.g., loads) keep
// their block and relative order. Clears the source location of each moved instruction. The function must pass verify()
// and be in SSA form, though its definitions need not dominate their uses. Afterward, it passes verify_ssa(). Throws
// std::logic_error if GlobalSchedule rejects the function, or if ordering a block would move one pinned instruction
// past another. If given a context, counts the moved and removed instructions and the removed parameters.
void global_code_motion(Function &fn, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
