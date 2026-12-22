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

#include "core/compile/ir_ssa/code_motion.hpp"
#include <optional>

namespace pepp::tc::ssa {
namespace {

// Returns true if the instruction may trap. An integer division or remainder may, unless its divisor is a constant
// other than 0 and -1. A shift may, unless its count is a constant less than the width of the instruction's class.
bool may_trap(const Function &fn, const Ins &ins) {
  const std::optional<i64> right = integer_constant(fn, ins.args[1]);
  switch (ins.op.op) {
  case Op::Div: [[fallthrough]];
  case Op::Rem: [[fallthrough]];
  case Op::Udiv: [[fallthrough]];
  case Op::Urem: {
    if (!is_integer(ins.cls)) return false;
    else if (!right) return true;
    // Compare bit patterns, since 65535 in i16 is also -1.
    const u64 ones = mask_of(ins.cls);
    const u64 divisor = static_cast<u64>(*right) & ones;
    return divisor == 0 || divisor == ones;
  }
  // The count is an int, so compare it without truncating to the instruction's class. A negative count then exceeds
  // every width.
  case Op::Sar: [[fallthrough]];
  case Op::Shr: [[fallthrough]];
  case Op::Shl: return !right || static_cast<u64>(*right) >= width_of(ins.cls);
  default: return false;
  }
}

} // namespace

bool is_pinned(const Function &fn, const Ins &ins) { return op_info(ins.op.op).pinned || may_trap(fn, ins); }

bool is_removable(const Ins &ins) {
  const Op op = ins.op.op;
  return !op_info(op).pinned || op == Op::Alloc || (op == Op::Load && !is_volatile(ins.op));
}

} // namespace pepp::tc::ssa
