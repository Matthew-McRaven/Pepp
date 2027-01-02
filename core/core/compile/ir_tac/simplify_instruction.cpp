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

#include "core/compile/ir_tac/simplify_instruction.hpp"
#include "core/compile/ir_tac/fold_constants.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::tac {
namespace {

// Sign-extends each integer constant, since gvn compares constants by index, and -1 and 65535 are one i16 value.
void sign_extend_constants(Function &fn, Ins &ins, const DataLayout &layout) {
  const auto constraints = opcode_info(ins.op.opcode).operand_constraints();
  for (std::size_t i = 0; i < constraints.size(); ++i) {
    const std::optional<i64> value = integer_constant(fn, ins.args[i]);
    const auto cls = operand_class(constraints[i], ins.cls, layout, ins.op.unchecked_type());
    if (!value || !cls || is_floating(*cls)) continue;
    ins.args[i] = fn.get_con(Con{sign_extend(static_cast<u64>(*value), *cls)});
  }
}

// Rewrites x - c as x + -c, so that x - 1 merges with x + -1 and only add needs reassociating.
void rewrite_sub_as_add(Function &fn, Ins &ins) {
  const Ref rhs = ins.args[1];
  if (ins.op.opcode != Opcode::Sub || rhs.kind != RefKind::Con) return;
  const auto negation = fold_constants(Opcode::Sub, ins.cls, fn.cons[zero_con.index], fn.cons[rhs.index]);
  if (!negation) return;
  ins.op = Opcode::Add;
  ins.args[1] = fn.get_con(*negation);
}

// Returns false for an operand whose class differs from the result's, since it cannot replace the result.
bool is_redundant_extension(const Function &fn, const Ins &ins, const KnownWidths &widths) {
  if (class_of(fn, ins.args[0]) != ins.cls) return false;
  const DataType type = ins.op.type();
  const Widths operand = widths.resolve(ins.args[0], ins.cls);
  return (type.encoding == Encoding::Signed ? operand.significant_bits : operand.active_bits) <= type.bits;
}

// Returns true if a mask of 2^k - 1 keeps every active bit of the first operand.
bool is_redundant_mask(const Function &fn, const Ins &ins, const KnownWidths &widths) {
  const auto constant = integer_constant(fn, ins.args[1]);
  if (!constant) return false;
  const u64 mask = static_cast<u64>(*constant) & mask_of(ins.cls);
  return (mask & (mask + 1)) == 0 && widths.resolve(ins.args[0], ins.cls).active_bits <= bits::unsigned_bitcount(mask);
}

} // namespace

std::optional<Con> fold_instruction(const Function &fn, const Ins &ins) {
  Ref lhs = ins.args[0], rhs = ins.args[1] ? ins.args[1] : zero_con;
  // x compares with itself as 0 does with 0. fold_constants() rejects a float cmp, whose result may differ for a NaN.
  if (ins.op.opcode == Opcode::Cmp && lhs.is_tmp() && lhs == rhs) lhs = rhs = zero_con;
  if (lhs.kind != RefKind::Con || rhs.kind != RefKind::Con) return std::nullopt;
  return fold_constants(ins.op, ins.cls, fn.cons[lhs.index], fn.cons[rhs.index]);
}

void canonicalize_constants(Function &fn, Ins &ins, const DataLayout &layout) {
  sign_extend_constants(fn, ins, layout);
  rewrite_sub_as_add(fn, ins);
}

Ref simplify_instruction(const Function &fn, const Ins &ins, const KnownWidths &widths) {
  const Ref lhs = ins.args[0], rhs = ins.args[1];
  // Skip floats, since -0.0 + 0.0 is +0.0, and undef, since two reads of it may differ.
  if (!is_integer(ins.cls) || lhs == undef) return {};
  const OpcodeInfo &info = opcode_info(ins.op.opcode);
  const bool rhs_is_identity = info.identity && integer_constant(fn, rhs) == info.identity;
  if (rhs_is_identity || (info.idempotent && lhs == rhs)) return lhs;
  else if ((ins.op.opcode == Opcode::Mul || ins.op.opcode == Opcode::And) && integer_constant(fn, rhs) == 0) return rhs;
  else if (ins.op.opcode == Opcode::Ext && is_redundant_extension(fn, ins, widths)) return lhs;
  else if (ins.op.opcode == Opcode::And && is_redundant_mask(fn, ins, widths)) return lhs;
  return {};
}

} // namespace pepp::tc::tac
