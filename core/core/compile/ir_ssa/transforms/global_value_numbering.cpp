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
#include <array>
#include <bit>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/code_motion.hpp"
#include "core/compile/ir_ssa/fold_constants.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/hash/fnv.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by GlobalValueNumberingCounter minus first_pass_counter.
constexpr std::array<std::string_view, 6> counter_names{"instructions_merged",     "copies_replaced",
                                                        "block_params_replaced",   "instructions_folded",
                                                        "instructions_simplified", "instructions_reassociated"};
static_assert(counter_names.size() == std::to_underlying(GlobalValueNumberingCounter::Count) - first_pass_counter,
              "global_value_numbering: name every GlobalValueNumberingCounter");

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

// Returns the edges into the block from reachable predecessors.
std::vector<const BlockCall *> reachable_edges(const ControlFlowGraph &cfg, const Block &block) {
  std::vector<const BlockCall *> ret;
  for (const Block *pred : cfg.preds(&block))
    if (cfg.is_reachable(pred))
      for (const BlockCall &target : pred->jump.successors())
        if (target.block == &block) ret.push_back(&target);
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

  // Returns the value at the end of the operand's chain of replacements.
  Ref resolve(Ref ref) const {
    while (ref.is_tmp() && replacements[ref.index]) ref = replacements[ref.index];
    return ref;
  }

  // Returns the one value passed to the parameter, ignoring edges which pass it back. Returns null if values differ.
  Ref only_argument(std::span<const BlockCall *const> edges, const Block &block, std::size_t index) const {
    const Ref param = Ref::tmp(block.params[index]);
    Ref ret;
    for (const BlockCall *edge : edges) {
      const Ref arg = resolve(edge->args[index]);
      if (arg == param) continue;
      else if (ret && ret != arg) return {};
      ret = arg;
    }
    return ret;
  }

  // Returns the value of an earlier parameter with equal arguments on every edge. If none has them, returns null.
  Ref earlier_param(std::span<const BlockCall *const> edges, const Block &block, std::size_t index) const {
    for (std::size_t earlier = 0; earlier < index; ++earlier)
      if (std::ranges::all_of(
              edges, [&](const BlockCall *edge) { return resolve(edge->args[earlier]) == resolve(edge->args[index]); }))
        return resolve(Ref::tmp(block.params[earlier]));
    return {};
  }

  // Records a replacement for each parameter with one incoming value, or with the arguments of an earlier one.
  void replace_params(const ControlFlowGraph &cfg, const Block &block) {
    const std::vector<const BlockCall *> edges = reachable_edges(cfg, block);
    for (std::size_t i = 0; i < block.params.size(); ++i) {
      Ref value = only_argument(edges, block, i);
      // A temporary holds one value, but two reads of undef may differ, so undef cannot replace a parameter.
      if (!value || value == undef) value = earlier_param(edges, block, i);
      if (!value) continue;
      replacements[block.params[i].value] = value;
      ++block_params_replaced;
    }
  }

  // Returns the constant to which the instruction folds, or nullopt.
  std::optional<Con> fold(const Ins &ins) const {
    Ref lhs = ins.args[0], rhs = ins.args[1] ? ins.args[1] : zero_con;
    // x compares with itself as 0 does with 0. fold_constants() rejects a float cmp, whose result may differ for a NaN.
    if (ins.op.op == Op::Cmp && lhs.is_tmp() && lhs == rhs) lhs = rhs = zero_con;
    if (lhs.kind != RefKind::Con || rhs.kind != RefKind::Con) return std::nullopt;
    return fold_constants(ins.op, ins.cls, fn.cons[lhs.index], fn.cons[rhs.index]);
  }

  // Sign-extends each integer constant operand, since merge() compares constants by index and -1 and 65535 are one i16
  // value.
  void sign_extend_constants(Ins &ins) {
    const auto constraints = op_info(ins.op.op).operand_constraints();
    for (std::size_t i = 0; i < constraints.size(); ++i) {
      const std::optional<i64> value = integer_constant(fn, ins.args[i]);
      const auto cls = operand_class(constraints[i], ins.cls, layout, ins.op.unchecked_type());
      if (!value || !cls || is_floating(*cls)) continue;
      const u64 extended = bits::sign_extend(static_cast<u64>(*value), size_of(*cls));
      ins.args[i] = Builder(fn).get_con(Con{static_cast<i64>(extended)});
    }
  }

  // Rewrites x - c as x + -c for an integer c, so that x - 1 merges with x + -1 and only add needs reassociating.
  void rewrite_sub_as_add(Ins &ins) {
    const Ref rhs = ins.args[1];
    if (ins.op.op != Op::Sub || rhs.kind != RefKind::Con) return;
    const auto negation = fold_constants(Op::Sub, ins.cls, fn.cons[zero_con.index], fn.cons[rhs.index]);
    if (!negation) return;
    ins.op = Op::Add;
    ins.args[1] = Builder(fn).get_con(*negation);
  }

  // Reassociates (y op c1) op c2 as y op (c1 op c2) for an associative op, after LLVM's Reassociate but only for two
  // constants. Reverse postorder visits the inner instruction first, so one step collapses a longer chain.
  void reassociate(Ins &ins) {
    const Ref lhs = ins.args[0], rhs = ins.args[1];
    if (!is_integer(ins.cls) || !op_info(ins.op.op).associative || !lhs.is_tmp() || rhs.kind != RefKind::Con) return;
    const Ins *inner = definitions[lhs.index];
    // Two reads of undef may differ, so never move undef out of the inner instruction.
    if (!inner || inner->op != ins.op || inner->args[0] == undef || inner->args[1].kind != RefKind::Con) return;
    const auto constant = fold_constants(ins.op, ins.cls, fn.cons[inner->args[1].index], fn.cons[rhs.index]);
    if (!constant) return;
    ins.args = {inner->args[0], Builder(fn).get_con(*constant)};
    ++instructions_reassociated;
  }

  // Returns the first operand if OpInfo::identity or OpInfo::idempotent makes the instruction yield that operand.
  // Otherwise returns null.
  Ref simplify(const Ins &ins) const {
    const Ref lhs = ins.args[0], rhs = ins.args[1];
    // Skip float classes, since -0.0 + 0.0 is +0.0. Never replace a temporary with undef, since two reads of undef may
    // differ.
    if (!is_integer(ins.cls) || lhs == undef) return {};
    const OpInfo &info = op_info(ins.op.op);
    const bool rhs_is_identity = info.identity && integer_constant(fn, rhs) == info.identity;
    return rhs_is_identity || (info.idempotent && lhs == rhs) ? lhs : Ref{};
  }

  // Records a replacement for the result if an earlier instruction computes the same value. Otherwise adds the
  // instruction to first_instructions and definitions.
  void merge(Ins &ins) {
    const auto [found, added] = first_instructions.insert(&ins);
    if (added) {
      definitions[ins.to.index] = &ins;
      return;
    }
    Ins &kept = **found;
    if (kept.location() != ins.location()) kept.set_location({});
    replacements[ins.to.index] = kept.to;
    ++instructions_merged;
  }

  // Rewrites the operands, then records a replacement for the result of a copy or a foldable instruction. Otherwise, if
  // the instruction is unpinned, sign-extends its constants, rewrites a sub as an add, reassociates, and records a
  // replacement if the result simplifies or repeats an earlier one.
  void number(Ins &ins) {
    for_each_operand(fn, ins, [&](Ref &arg) { arg = resolve(arg); });
    if (!ins.to) return;
    if (is_commutative(ins.op) && is_out_of_order(ins.args[0], ins.args[1])) std::swap(ins.args[0], ins.args[1]);
    if (ins.op.op == Op::Copy && ins.args[0] != undef) {
      replacements[ins.to.index] = ins.args[0];
      ++copies_replaced;
    } else if (const std::optional<Con> constant = fold(ins)) {
      // Fold first, since is_pinned() returns true for every division by -1, including one which cannot trap.
      replacements[ins.to.index] = Builder(fn).get_con(*constant);
      ++instructions_folded;
    } else if (!is_pinned(fn, ins)) {
      // Sign extension would make an i16 alloc size of 32768 negative, so extend only the constants of unpinned
      // instructions.
      sign_extend_constants(ins);
      rewrite_sub_as_add(ins);
      reassociate(ins);
      if (const Ref operand = simplify(ins)) {
        replacements[ins.to.index] = operand;
        ++instructions_simplified;
      } else merge(ins);
    }
  }

  // Returns the operand of the jump after the replacements.
  Ref jump_value(const Jump &jump) {
    const Ref value = resolve(jump.arg);
    if (value == jump.arg) return value;
    // A switch cannot test a constant, so keep the temporary which holds it.
    else if (jump.op == JumpOp::Switch && value.kind == RefKind::Con) return jump.arg;
    const std::optional<i64> constant = integer_constant(fn, value);
    if (jump.op != JumpOp::Brif || !constant) return value;
    // A constant has no class, and the Pep/10 backend reads only its low word (0 in an i32 65536), so test 0 or 1.
    const bool is_nonzero = static_cast<u64>(*constant) & mask_of(fn.tmps[jump.arg.index].cls);
    return is_nonzero ? Builder(fn).get_con(Con{i64{1}}) : zero_con;
  }

  // Rewrites every operand and jump, in unreachable blocks too. The walk reaches a loop's parameters before numbering
  // the arguments passed along its back edge.
  void rewrite_uses() {
    const auto rewrite = [&](Ref &arg) { arg = resolve(arg); };
    for (Block *block : fn.blocks) {
      for (Ins &ins : block->ins) for_each_operand(fn, ins, rewrite);
      block->jump.arg = jump_value(block->jump);
      for (BlockCall &target : block->jump.successors()) std::ranges::for_each(target.args, rewrite);
    }
  }
};

} // namespace

std::string_view global_value_numbering_counter_name(u32 index) noexcept {
  return pass_counter_name(counter_names, index);
}

void global_value_numbering(Function &fn, const c::DataLayout &layout, PassContext *context) {
  const ControlFlowGraph cfg(fn);
  ValueNumbering numbering{fn, layout, std::vector<Ref>(fn.tmps.size())};
  // Reverse postorder visits each definition before its uses.
  for (Block *block : cfg.rpo) {
    if (block != fn.start()) numbering.replace_params(cfg, *block);
    for (Ins &ins : block->ins) numbering.number(ins);
  }
  numbering.rewrite_uses();
  if (context) {
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::InstructionsMerged),
                   numbering.instructions_merged);
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::CopiesReplaced), numbering.copies_replaced);
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::BlockParamsReplaced),
                   numbering.block_params_replaced);
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::InstructionsFolded),
                   numbering.instructions_folded);
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::InstructionsSimplified),
                   numbering.instructions_simplified);
    context->count(fn, std::to_underlying(GlobalValueNumberingCounter::InstructionsReassociated),
                   numbering.instructions_reassociated);
  }
}

} // namespace pepp::tc::ssa
