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

#include "core/compile/ir_ssa/transforms/global_value_numbering.hpp"
#include <algorithm>
#include <bit>
#include <optional>
#include <span>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/code_motion.hpp"
#include "core/compile/ir_ssa/fold_constants.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/simplify_instruction.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/hash/fnv.hpp"

namespace pepp::tc::ssa {
namespace {

struct InsHash {
  std::size_t operator()(const Ins *ins) const noexcept {
    u64 ret = fnv_1a(std::bit_cast<u32>(ins->op));
    ret = fnv_1a(std::to_underlying(ins->cls), ret);
    for (const Ref arg : ins->args) ret = fnv_1a(arg.index, fnv_1a(std::to_underlying(arg.kind), ret));
    return ret;
  }
};

struct InsEqual {
  bool operator()(const Ins *lhs, const Ins *rhs) const noexcept {
    return lhs->op == rhs->op && lhs->cls == rhs->cls && lhs->args == rhs->args;
  }
};

// Returns true if the second operand sorts first. Temporaries precede constants, and lower indices precede higher.
bool is_out_of_order(Ref first, Ref second) {
  return std::pair{first.kind, first.index} > std::pair{second.kind, second.index};
}

std::vector<const BlockCall *> reachable_edges(const ControlFlowGraph &cfg, const Block &block) {
  std::vector<const BlockCall *> ret;
  for (const auto &[pred, target] : cfg.incoming_edges(&block))
    if (cfg.is_reachable(pred)) ret.push_back(&pred->jump.successors()[target]);
  return ret;
}

// The state of one walk over a function.
struct ValueNumbering {
  Function &fn;
  const c::DataLayout &layout;
  // Indexed by TmpID, null for no replacement. We store one resolved value per temporary, so every chain ends.
  std::vector<Ref> replacements;
  // The first instruction seen with each operation, class and operands.
  std::unordered_set<Ins *, InsHash, InsEqual> first_instructions{};
  // Indexed by TmpID. Null unless first_instructions holds the defining instruction.
  std::vector<const Ins *> definitions = std::vector<const Ins *>(fn.tmps.size());
  u64 instructions_merged = 0;
  u64 copies_replaced = 0;
  u64 block_params_replaced = 0;
  u64 instructions_folded = 0;
  u64 instructions_simplified = 0;
  u64 instructions_reassociated = 0;

  Ref resolve(Ref ref) const {
    while (ref.is_tmp() && replacements[ref.index]) ref = replacements[ref.index];
    return ref;
  }
};

// Returns the one value passed to the parameter, ignoring edges passing it back, or null if the values differ.
Ref only_argument(const ValueNumbering &numbering, std::span<const BlockCall *const> edges, const Block &block,
                  std::size_t index) {
  const Ref param = Ref::tmp(block.params[index]);
  Ref ret;
  for (const BlockCall *edge : edges) {
    const Ref arg = numbering.resolve(edge->args[index]);
    if (arg == param) continue;
    else if (ret && ret != arg) return {};
    ret = arg;
  }
  return ret;
}

// Returns the value of an earlier parameter with equal arguments on every edge, or null.
Ref earlier_param(const ValueNumbering &numbering, std::span<const BlockCall *const> edges, const Block &block,
                  std::size_t index) {
  for (std::size_t earlier = 0; earlier < index; ++earlier)
    if (std::ranges::all_of(edges, [&](const BlockCall *edge) {
          return numbering.resolve(edge->args[earlier]) == numbering.resolve(edge->args[index]);
        }))
      return numbering.resolve(Ref::tmp(block.params[earlier]));
  return {};
}

void replace_params(ValueNumbering &numbering, const ControlFlowGraph &cfg, const Block &block) {
  const std::vector<const BlockCall *> edges = reachable_edges(cfg, block);
  for (std::size_t i = 0; i < block.params.size(); ++i) {
    Ref value = only_argument(numbering, edges, block, i);
    // A temporary holds one value, but two reads of undef may differ, so undef cannot replace a parameter.
    if (!value || value == undef) value = earlier_param(numbering, edges, block, i);
    if (!value) continue;
    numbering.replacements[block.params[i].value] = value;
    ++numbering.block_params_replaced;
  }
}

// Reassociates (y op c1) op c2 as y op (c1 op c2), a two-constant case of LLVM's Reassociate. Reverse postorder
// visits the inner instruction first, so one step collapses a longer chain.
void reassociate(ValueNumbering &numbering, Ins &ins) {
  const Ref lhs = ins.args[0], rhs = ins.args[1];
  if (!is_integer(ins.cls) || !op_info(ins.op.op).associative || !lhs.is_tmp() || rhs.kind != RefKind::Con) return;
  const Ins *inner = numbering.definitions[lhs.index];
  // Two reads of undef may differ, so never move undef out of the inner instruction.
  if (!inner || inner->op != ins.op || inner->args[0] == undef || inner->args[1].kind != RefKind::Con) return;
  const auto constant =
      fold_constants(ins.op, ins.cls, numbering.fn.cons[inner->args[1].index], numbering.fn.cons[rhs.index]);
  if (!constant) return;
  ins.args = {inner->args[0], Builder(numbering.fn).get_con(*constant)};
  ++numbering.instructions_reassociated;
}

// Reuses the result of an equal earlier instruction, and clears the earlier one's source location if the two differ.
void merge(ValueNumbering &numbering, Ins &ins) {
  const auto [found, added] = numbering.first_instructions.insert(&ins);
  if (added) {
    numbering.definitions[ins.to.index] = &ins;
    return;
  }
  Ins &kept = **found;
  if (kept.location() != ins.location()) kept.set_location({});
  numbering.replacements[ins.to.index] = kept.to;
  ++numbering.instructions_merged;
}

// Resolves the operands, then records a replacement for the result of a copy or foldable instruction, except a copy
// of undef. Rewrites or merges only unpinned instructions.
void number(ValueNumbering &numbering, Ins &ins) {
  Function &fn = numbering.fn;
  for_each_operand(fn, ins, [&](Ref &arg) { arg = numbering.resolve(arg); });
  if (!ins.to) return;
  if (is_commutative(ins.op) && is_out_of_order(ins.args[0], ins.args[1])) std::swap(ins.args[0], ins.args[1]);
  if (ins.op.op == Op::Copy && ins.args[0] != undef) {
    numbering.replacements[ins.to.index] = ins.args[0];
    ++numbering.copies_replaced;
  } else if (const std::optional<Con> constant = fold_instruction(fn, ins)) {
    numbering.replacements[ins.to.index] = Builder(fn).get_con(*constant);
    ++numbering.instructions_folded;
  } else if (!is_pinned(fn, ins)) {
    canonicalize_constants(fn, ins, numbering.layout);
    reassociate(numbering, ins);
    if (const Ref operand = simplify_instruction(fn, ins)) {
      numbering.replacements[ins.to.index] = operand;
      ++numbering.instructions_simplified;
    } else merge(numbering, ins);
  }
}

Ref jump_value(ValueNumbering &numbering, const Jump &jump) {
  const Ref value = numbering.resolve(jump.arg);
  if (value == jump.arg) return value;
  // A switch cannot test a constant, so keep the temporary holding the constant.
  else if (jump.op == JumpOp::Switch && value.kind == RefKind::Con) return jump.arg;
  const std::optional<i64> constant = integer_constant(numbering.fn, value);
  if (jump.op != JumpOp::Brif || !constant) return value;
  // A constant has no class, and the Pep/10 backend reads only its low word (0 in an i32 65536), so test 0 or 1.
  const bool is_nonzero = static_cast<u64>(*constant) & mask_of(numbering.fn.tmps[jump.arg.index].cls);
  return is_nonzero ? Builder(numbering.fn).get_con(Con{i64{1}}) : zero_con;
}

// Rewrites every operand and jump, since the walk skips unreachable blocks and reaches a loop's parameters before
// numbering back-edge arguments.
void rewrite_uses(ValueNumbering &numbering) {
  const auto rewrite = [&](Ref &arg) { arg = numbering.resolve(arg); };
  for (Block *block : numbering.fn.blocks) {
    for (Ins &ins : block->ins) for_each_operand(numbering.fn, ins, rewrite);
    block->jump.arg = jump_value(numbering, block->jump);
    for (BlockCall &target : block->jump.successors()) std::ranges::for_each(target.args, rewrite);
  }
}

} // namespace

void global_value_numbering(Function &fn, const c::DataLayout &layout, PassContext *context) {
  const ControlFlowGraph cfg(fn);
  ValueNumbering numbering{fn, layout, std::vector<Ref>(fn.tmps.size())};
  // Reverse postorder visits each definition before its uses.
  for (Block *block : cfg.rpo) {
    if (block != fn.start()) replace_params(numbering, cfg, *block);
    for (Ins &ins : block->ins) number(numbering, ins);
  }
  rewrite_uses(numbering);
  if (context) {
    context->count(fn, GlobalValueNumberingCounter::InstructionsMerged, numbering.instructions_merged);
    context->count(fn, GlobalValueNumberingCounter::CopiesReplaced, numbering.copies_replaced);
    context->count(fn, GlobalValueNumberingCounter::BlockParamsReplaced, numbering.block_params_replaced);
    context->count(fn, GlobalValueNumberingCounter::InstructionsFolded, numbering.instructions_folded);
    context->count(fn, GlobalValueNumberingCounter::InstructionsSimplified, numbering.instructions_simplified);
    context->count(fn, GlobalValueNumberingCounter::InstructionsReassociated, numbering.instructions_reassociated);
  }
}

} // namespace pepp::tc::ssa
