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
#include <ranges>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/known_widths.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/code_motion.hpp"
#include "core/compile/ir_ssa/fold_constants.hpp"
#include "core/compile/ir_ssa/module.hpp"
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

// A temporary's proven value in every block dominated by `block`. A null constant means only that the temporary is
// nonzero.
struct BranchFact {
  const Block *block;
  Ref constant;
};

struct ValueNumbering {
  Function &fn;
  const DataLayout &layout;
  const DominatorTree &dominators;
  // The walk keeps the value of every temporary, so bounds computed before it hold throughout.
  const KnownWidths &widths;
  // Indexed by TmpID, null for no replacement. We store one resolved value per temporary, so every chain ends.
  std::vector<Ref> replacements;
  // The first instruction seen with each operation, class and operands.
  std::unordered_set<Ins *, InsHash, InsEqual> first_instructions{};
  // Indexed by TmpID. Null unless first_instructions holds the defining instruction.
  std::vector<const Ins *> definitions = std::vector<const Ins *>(fn.tmps.size());
  // Keyed by TmpID. Few temporaries have a fact.
  std::unordered_map<u32, std::vector<BranchFact>> facts{};
  u64 instructions_merged = 0;
  u64 copies_replaced = 0;
  u64 block_params_replaced = 0;
  u64 instructions_folded = 0;
  u64 instructions_simplified = 0;
  u64 instructions_reassociated = 0;
  u64 jumps_folded = 0;
  u64 equalities_propagated = 0;

  Ref resolve(Ref ref) const {
    while (ref.is_tmp() && replacements[ref.index]) ref = replacements[ref.index];
    return ref;
  }
};

// Returns an equality fact holding in the block for the value, otherwise a nonzero fact, otherwise null.
const BranchFact *find_fact(const ValueNumbering &numbering, Ref ref, const Block &block) {
  if (!ref.is_tmp()) return nullptr;
  const auto found = numbering.facts.find(ref.index);
  if (found == numbering.facts.end()) return nullptr;
  const BranchFact *ret = nullptr;
  for (const BranchFact &fact : found->second)
    if (!numbering.dominators.dominates(fact.block, &block)) continue;
    else if (fact.constant) return &fact;
    else ret = &fact;
  return ret;
}

// Returns the resolved operand, or a constant proven equal to it in the block.
Ref value_in(const ValueNumbering &numbering, Ref ref, const Block &block) {
  const Ref resolved = numbering.resolve(ref);
  const BranchFact *fact = find_fact(numbering, resolved, block);
  return fact && fact->constant ? fact->constant : resolved;
}

void rewrite_operand(ValueNumbering &numbering, Ref &arg, const Block &block) {
  const Ref value = value_in(numbering, arg, block);
  if (value != numbering.resolve(arg)) ++numbering.equalities_propagated;
  arg = value;
}

// Returns true if the only fact holding in the block is that the value is nonzero.
bool is_known_nonzero(const ValueNumbering &numbering, Ref ref, const Block &block) {
  const BranchFact *fact = find_fact(numbering, ref, block);
  return fact && !fact->constant;
}

Ref one_con(Function &fn) { return Builder(fn).get_con(Con{i64{1}}); }

bool is_equality(Predicate predicate) { return predicate == Predicate::Eq || predicate == Predicate::Ne; }

// Records the facts implied in the block by a zero or nonzero condition.
void record_condition(ValueNumbering &numbering, const Block &block, Ref condition, bool is_nonzero) {
  const Ins *cmp = numbering.definitions[condition.index];
  if (cmp && cmp->op.op != Op::Cmp) cmp = nullptr;
  Ref constant = zero_con;
  // A cmp yields 0 or 1.
  if (is_nonzero) constant = cmp ? one_con(numbering.fn) : Ref{};
  numbering.facts[condition.index].push_back({&block, constant});
  if (!cmp || !is_equality(cmp->op.predicate())) return;
  const Ref lhs = cmp->args[0];
  const std::optional<i64> rhs = integer_constant(numbering.fn, cmp->args[1]);
  if (!lhs.is_tmp() || !rhs || !is_integer(numbering.fn.tmps[lhs.index].cls)) return;
  const bool is_equal = is_nonzero == (cmp->op.predicate() == Predicate::Eq);
  if (*rhs == 0) record_condition(numbering, block, lhs, !is_equal);
  else if (is_equal) numbering.facts[lhs.index].push_back({&block, cmp->args[1]});
}

// Records facts from the brif or switch ending the block. Only a target with one reachable incoming edge gets facts,
// since another edge may enter with a different value.
void record_facts(ValueNumbering &numbering, const ControlFlowGraph &cfg, const Block &block) {
  const Jump &jump = block.jump;
  const Ref value = value_in(numbering, jump.arg, block);
  if (!value.is_tmp()) return;
  const auto targets = jump.successors();
  for (std::size_t i = 0; i < targets.size(); ++i) {
    const Block &target = *targets[i].block;
    if (reachable_edges(cfg, target).size() != 1) continue;
    else if (jump.op == JumpOp::Brif) record_condition(numbering, target, value, i == 0);
    // Skips targets[0], the default, which many values reach.
    else if (jump.op == JumpOp::Switch && i > 0) {
      const ValueClass cls = class_of(numbering.fn, value);
      const Con constant{sign_extend(static_cast<u64>(jump.case_values[i - 1]), cls)};
      numbering.facts[value.index].push_back({&target, Builder(numbering.fn).get_con(constant)});
    }
  }
}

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

// Returns true if this call replaces any parameter.
bool replace_params(ValueNumbering &numbering, const ControlFlowGraph &cfg, const Block &block) {
  const std::vector<const BlockCall *> edges = reachable_edges(cfg, block);
  bool replaced = false;
  for (std::size_t i = 0; i < block.params.size(); ++i) {
    if (numbering.replacements[block.params[i].value]) continue;
    Ref value = only_argument(numbering, edges, block, i);
    // A temporary holds one value, but two reads of undef may differ, so undef cannot replace a parameter.
    if (!value || value == undef) value = earlier_param(numbering, edges, block, i);
    if (!value) continue;
    numbering.replacements[block.params[i].value] = value;
    ++numbering.block_params_replaced;
    replaced = true;
  }
  return replaced;
}

// Reassociates (y op c1) op c2 as y op (c1 op c2), a two-constant case of LLVM's Reassociate. Reverse postorder
// visits the inner instruction first, so one step collapses a longer chain.
void reassociate(ValueNumbering &numbering, Ins &ins, const Block &block) {
  const Ref lhs = ins.args[0], rhs = ins.args[1];
  if (!is_integer(ins.cls) || !op_info(ins.op.op).associative || !lhs.is_tmp() || rhs.kind != RefKind::Con) return;
  const Ins *inner = numbering.definitions[lhs.index];
  // Two reads of undef may differ, so never move undef out of the inner instruction.
  if (!inner || inner->op != ins.op || inner->args[0] == undef || inner->args[1].kind != RefKind::Con) return;
  // number() folds before reassociating, so an operand proven constant here would end up in an unfolded instruction.
  else if (value_in(numbering, inner->args[0], block) != inner->args[0]) return;
  const auto constant =
      fold_constants(ins.op, ins.cls, numbering.fn.cons[inner->args[1].index], numbering.fn.cons[rhs.index]);
  if (!constant) return;
  ins.args = {inner->args[0], Builder(numbering.fn).get_con(*constant)};
  ++numbering.instructions_reassociated;
}

// Folds an eq or ne between 0 and a value known nonzero in the block. Returns null for other instructions.
Ref fold_nonzero_compare(ValueNumbering &numbering, const Ins &ins, const Block &block) {
  if (ins.op.op != Op::Cmp || integer_constant(numbering.fn, ins.args[1]) != 0) return {};
  const Predicate predicate = ins.op.predicate();
  if (!is_equality(predicate) || !is_known_nonzero(numbering, ins.args[0], block)) return {};
  return predicate == Predicate::Ne ? one_con(numbering.fn) : zero_con;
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

// Rewrites the operands, then records a replacement for the result of a copy or foldable instruction, except a copy of
// undef. Rewrites or merges only unpinned instructions.
void number(ValueNumbering &numbering, Ins &ins, const Block &block) {
  Function &fn = numbering.fn;
  for_each_operand(fn, ins, [&](Ref &arg) { rewrite_operand(numbering, arg, block); });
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
    reassociate(numbering, ins, block);
    if (const Ref result = fold_nonzero_compare(numbering, ins, block)) {
      numbering.replacements[ins.to.index] = result;
      ++numbering.instructions_folded;
    } else if (const Ref operand = simplify_instruction(fn, ins, numbering.widths)) {
      numbering.replacements[ins.to.index] = operand;
      ++numbering.instructions_simplified;
    } else merge(numbering, ins);
  }
}

// Rewrites the operand of the block's jump, and folds a brif or switch on a known value. A switch tests only a
// temporary, so if the operand resolves to an address, the switch keeps its temporary.
void rewrite_jump(ValueNumbering &numbering, Block &block) {
  Jump &jump = block.jump;
  Ref value = jump.arg;
  rewrite_operand(numbering, value, block);
  std::optional<i64> constant = integer_constant(numbering.fn, value);
  // brif tests only for zero, so fold a known-nonzero condition as 1.
  if (jump.op == JumpOp::Brif && is_known_nonzero(numbering, value, block)) constant = 1;
  if (constant && (jump.op == JumpOp::Brif || jump.op == JumpOp::Switch)) {
    // A constant has no class, so take the class of the unresolved operand.
    fold_jump(jump, static_cast<u64>(*constant), class_of(numbering.fn, jump.arg));
    ++numbering.jumps_folded;
  } else if (jump.op != JumpOp::Switch || value.kind != RefKind::Con) jump.arg = value;
}

// Rewrites every operand and jump, since the walk skips unreachable blocks and reaches a loop's parameters before
// numbering back-edge arguments.
void rewrite_uses(ValueNumbering &numbering) {
  for (Block *block : numbering.fn.blocks) {
    const auto rewrite = [&](Ref &arg) { rewrite_operand(numbering, arg, *block); };
    for (Ins &ins : block->ins) for_each_operand(numbering.fn, ins, rewrite);
    rewrite_jump(numbering, *block);
    for (BlockCall &target : block->jump.successors()) std::ranges::for_each(target.args, rewrite);
  }
}

// Moves the definitions needed by reachable blocks out of the newly unreachable ones and into the start block, for
// global_code_motion() to place. Callers must pass the reverse postorder from before the folds.
void hoist_needed_definitions(Function &fn, std::span<Block *const> rpo) {
  const ControlFlowGraph folded(fn);
  std::vector<bool> needed(fn.tmps.size());
  const auto need = [&](Ref ref) {
    if (ref.is_tmp()) needed[ref.index] = true;
  };
  for (const Block *block : folded.rpo) for_each_use(fn, *block, need);
  // One backward pass finds every needed definition, since each precedes its readers in rpo.
  std::vector<Ins> moved;
  for (Block *block : std::views::reverse(rpo)) {
    if (folded.is_reachable(block)) continue;
    for (std::size_t i = block->ins.size(); i-- > 0;) {
      Ins &ins = block->ins[i];
      if (!ins.to || !needed[ins.to.index] || is_pinned(fn, ins)) continue;
      for_each_operand(fn, ins, need);
      ins.set_location({});
      moved.push_back(ins);
      block->ins.erase(block->ins.begin() + static_cast<std::ptrdiff_t>(i));
    }
  }
  fn.start()->ins.insert(fn.start()->ins.end(), moved.rbegin(), moved.rend());
}

} // namespace

void global_value_numbering(Function &fn, const Module &module, PassContext &context) {
  const ControlFlowGraph cfg(fn);
  const DominatorTree dominators(fn, cfg);
  const KnownWidths widths(fn, cfg);
  ValueNumbering numbering{fn, module.layout, dominators, widths, std::vector<Ref>(fn.tmps.size())};
  // Reverse postorder visits each definition before its uses.
  for (Block *block : cfg.rpo) {
    if (block != fn.start()) replace_params(numbering, cfg, *block);
    for (Ins &ins : block->ins) number(numbering, ins, *block);
    record_facts(numbering, cfg, *block);
  }
  // The walk compares some parameters before replacing the values passed to them, so another round finds more.
  bool replaced;
  do {
    replaced = false;
    for (Block *block : cfg.rpo)
      if (block != fn.start()) replaced |= replace_params(numbering, cfg, *block);
  } while (replaced);
  rewrite_uses(numbering);
  // Hoist last, since moving instructions invalidates the pointers in first_instructions and definitions.
  if (numbering.jumps_folded > 0) hoist_needed_definitions(fn, cfg.rpo);
  context.count(fn, GlobalValueNumberingCounter::InstructionsMerged, numbering.instructions_merged);
  context.count(fn, GlobalValueNumberingCounter::CopiesReplaced, numbering.copies_replaced);
  context.count(fn, GlobalValueNumberingCounter::BlockParamsReplaced, numbering.block_params_replaced);
  context.count(fn, GlobalValueNumberingCounter::InstructionsFolded, numbering.instructions_folded);
  context.count(fn, GlobalValueNumberingCounter::InstructionsSimplified, numbering.instructions_simplified);
  context.count(fn, GlobalValueNumberingCounter::InstructionsReassociated, numbering.instructions_reassociated);
  context.count(fn, GlobalValueNumberingCounter::JumpsFolded, numbering.jumps_folded);
  context.count(fn, GlobalValueNumberingCounter::EqualitiesPropagated, numbering.equalities_propagated);
}

} // namespace pepp::tc::ssa
