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

#include "core/compile/ir_tac/transforms/global_value_numbering.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <ranges>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/dominator_tree.hpp"
#include "core/compile/ir_tac/analysis/known_widths.hpp"
#include "core/compile/ir_tac/code_motion.hpp"
#include "core/compile/ir_tac/fold_constants.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/simplify_instruction.hpp"
#include "core/compile/ir_tac/transforms/remove_unreachable_blocks.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/ds/dynamic_bitset.hpp"
#include "core/ds/hash/fnv.hpp"

namespace pepp::tc::tac {
namespace {

struct InsHash {
  std::size_t operator()(const Ins *ins) const noexcept {
    u64 ret = bts::fnv_1a(std::bit_cast<u32>(ins->op));
    ret = bts::fnv_1a(std::to_underlying(ins->cls), ret);
    for (const Ref arg : ins->args) ret = bts::fnv_1a(arg.index, bts::fnv_1a(std::to_underlying(arg.kind), ret));
    return ret;
  }
};

struct InsEqual {
  bool operator()(const Ins *lhs, const Ins *rhs) const noexcept {
    return lhs->op == rhs->op && lhs->cls == rhs->cls && lhs->args == rhs->args;
  }
};

// Orders temporaries before constants, and lower indices before higher ones.
bool is_out_of_order(Ref first, Ref second) {
  return std::pair{first.kind, first.index} > std::pair{second.kind, second.index};
}

// A temporary's value in the blocks dominated by `block`. A null constant means only that it is nonzero.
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
  // Indexed by TmpID, null for no replacement. We store only resolved values, so every chain ends.
  std::vector<Ref> replacements;
  // The first instruction seen with each operation, class and operands.
  std::unordered_set<Ins *, InsHash, InsEqual> first_instructions{};
  // Indexed by TmpID. Null unless first_instructions holds the defining instruction.
  std::vector<const Ins *> definitions = std::vector<const Ins *>(fn.tmps.size());
  // Keyed by TmpID.
  std::unordered_map<u32, std::vector<BranchFact>> facts{};
  // Indexed by a GlobalValueNumberingCounter's distance from first_pass_counter.
  std::array<u64, global_value_numbering_counter_names.size()> counts{};

  u64 &count(GlobalValueNumberingCounter counter) { return counts[std::to_underlying(counter) - first_pass_counter]; }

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
  if (value != numbering.resolve(arg)) ++numbering.count(GlobalValueNumberingCounter::EqualitiesPropagated);
  arg = value;
}

// Returns true if the only fact holding in the block is that the value is nonzero.
bool is_known_nonzero(const ValueNumbering &numbering, Ref ref, const Block &block) {
  const BranchFact *fact = find_fact(numbering, ref, block);
  return fact && !fact->constant;
}

Ref one_con(Function &fn) { return fn.get_con(Con{i64{1}}); }

// Records the facts implied in the block by a zero or nonzero condition.
void record_condition(ValueNumbering &numbering, const Block &block, Ref condition, bool is_nonzero) {
  const Ins *cmp = numbering.definitions[condition.index];
  if (cmp && cmp->op.opcode != Opcode::Cmp) cmp = nullptr;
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

// Records facts from the `brif` or `switch` ending the block. Only a successor with one incoming edge gets
// facts, since another edge may bring a different value.
void record_facts(ValueNumbering &numbering, const ControlFlowGraph &cfg, const Block &block) {
  const Terminator &terminator = block.terminator;
  const Ref value = value_in(numbering, terminator.arg, block);
  if (!value.is_tmp()) return;
  const auto &successors = terminator.successors;
  for (std::size_t i = 0; i < successors.size(); ++i) {
    const Block &successor = *successors[i].block;
    if (cfg.incoming_edges(&successor).size() != 1) continue;
    else if (terminator.op == TerminatorOp::Brif) record_condition(numbering, successor, value, i == 0);
    // Skips successors[0], the default, which many values reach.
    else if (terminator.op == TerminatorOp::Switch && i > 0) {
      const ValueClass cls = class_of(numbering.fn, value);
      const Con constant{sign_extend(static_cast<u64>(terminator.case_values[i - 1]), cls)};
      numbering.facts[value.index].push_back({&successor, numbering.fn.get_con(constant)});
    }
  }
}

// Returns the one value passed to the parameter, ignoring edges passing it back, or null if the values differ.
Ref only_argument(const ValueNumbering &numbering, std::span<const IncomingEdge> edges, const Block &block,
                  std::size_t index) {
  const Ref param = Ref::tmp(block.params[index]);
  Ref ret;
  for (const IncomingEdge &edge : edges) {
    const Ref arg = numbering.resolve(edge.incoming_value(index));
    if (arg == param) continue;
    else if (ret && ret != arg) return {};
    ret = arg;
  }
  return ret;
}

// Returns the value of an earlier parameter with the same class and equal arguments on every edge, or null.
Ref earlier_param(const ValueNumbering &numbering, std::span<const IncomingEdge> edges, const Block &block,
                  std::size_t index) {
  const auto class_at = [&](std::size_t param) { return class_of(numbering.fn, Ref::tmp(block.params[param])); };
  for (std::size_t earlier = 0; earlier < index; ++earlier)
    // A constant has no class, so parameters of different widths may receive the same one.
    if (class_at(earlier) == class_at(index) && std::ranges::all_of(edges, [&](const IncomingEdge &edge) {
          return numbering.resolve(edge.incoming_value(earlier)) == numbering.resolve(edge.incoming_value(index));
        }))
      return numbering.resolve(Ref::tmp(block.params[earlier]));
  return {};
}

// Returns true if this call replaces any parameter.
bool replace_params(ValueNumbering &numbering, const ControlFlowGraph &cfg, const Block &block) {
  const std::vector<IncomingEdge> edges = cfg.incoming_edges(&block);
  bool replaced = false;
  for (std::size_t i = 0; i < block.params.size(); ++i) {
    if (numbering.replacements[block.params[i].value]) continue;
    Ref value = only_argument(numbering, edges, block, i);
    // Two reads of undef may differ, so undef cannot replace a parameter.
    if (!value || value == undef) value = earlier_param(numbering, edges, block, i);
    if (!value) continue;
    numbering.replacements[block.params[i].value] = value;
    ++numbering.count(GlobalValueNumberingCounter::BlockParamsReplaced);
    replaced = true;
  }
  return replaced;
}

// Reassociates (y op c1) op c2 as y op (c1 op c2), a two-constant case of LLVM's Reassociate.
void reassociate(ValueNumbering &numbering, Ins &ins, const Block &block) {
  const Ref lhs = ins.args[0], rhs = ins.args[1];
  if (!is_integer(ins.cls) || !opcode_info(ins.op.opcode).associative || !lhs.is_tmp() || rhs.kind != RefKind::Con)
    return;
  const Ins *inner = numbering.definitions[lhs.index];
  // Two reads of undef may differ, so never move undef out of the inner instruction.
  if (!inner || inner->op != ins.op || inner->args[0] == undef || inner->args[1].kind != RefKind::Con) return;
  // number() folds before reassociating, so an operand proven constant here would end up in an unfolded instruction.
  else if (value_in(numbering, inner->args[0], block) != inner->args[0]) return;
  const auto constant =
      fold_constants(ins.op, ins.cls, numbering.fn.cons[inner->args[1].index], numbering.fn.cons[rhs.index]);
  if (!constant) return;
  ins.args = {inner->args[0], numbering.fn.get_con(*constant)};
  ++numbering.count(GlobalValueNumberingCounter::InstructionsReassociated);
}

// Folds an eq or ne between 0 and a value known nonzero in the block. Returns null for other instructions.
Ref fold_nonzero_compare(ValueNumbering &numbering, const Ins &ins, const Block &block) {
  if (ins.op.opcode != Opcode::Cmp || integer_constant(numbering.fn, ins.args[1]) != 0) return {};
  const Predicate predicate = ins.op.predicate();
  if (!is_equality(predicate) || !is_known_nonzero(numbering, ins.args[0], block)) return {};
  return predicate == Predicate::Ne ? one_con(numbering.fn) : zero_con;
}

// Returns the location common to both IDs, or {}. Omits the scope if only the source locations match.
SourceLocationID merged_location(Function &fn, SourceLocationID first, SourceLocationID second) {
  if (first == second) return first;
  const support::SourceLocation source = fn.locations[first.value].source;
  return source == fn.locations[second.value].source ? fn.get_location(source) : SourceLocationID{};
}

// Reuses the result of an equal earlier instruction, which takes the merged location of both.
void merge(ValueNumbering &numbering, Ins &ins) {
  const auto [found, added] = numbering.first_instructions.insert(&ins);
  if (added) {
    numbering.definitions[ins.to.index] = &ins;
    return;
  }
  Ins &kept = **found;
  kept.set_location(merged_location(numbering.fn, kept.location(), ins.location()));
  numbering.replacements[ins.to.index] = kept.to;
  ++numbering.count(GlobalValueNumberingCounter::InstructionsMerged);
}

// Rewrites the operands, then records a replacement for the result of a copy or foldable instruction, except a copy of
// undef. Rewrites or merges only unpinned instructions.
void number(ValueNumbering &numbering, Ins &ins, const Block &block) {
  Function &fn = numbering.fn;
  for_each_operand(fn, ins, [&](Ref &arg) { rewrite_operand(numbering, arg, block); });
  if (!ins.to) return;
  if (is_commutative(ins.op) && is_out_of_order(ins.args[0], ins.args[1])) std::swap(ins.args[0], ins.args[1]);
  // Keeps a copy of undef, since two reads of undef may differ.
  if (ins.op.opcode == Opcode::Copy && ins.args[0] != undef) {
    numbering.replacements[ins.to.index] = ins.args[0];
    ++numbering.count(GlobalValueNumberingCounter::CopiesReplaced);
  } else if (const std::optional<Con> constant = fold_instruction(fn, ins)) {
    numbering.replacements[ins.to.index] = fn.get_con(*constant);
    ++numbering.count(GlobalValueNumberingCounter::InstructionsFolded);
  } else if (!is_pinned(fn, ins)) {
    canonicalize_constants(fn, ins, numbering.layout);
    reassociate(numbering, ins, block);
    if (const Ref result = fold_nonzero_compare(numbering, ins, block)) {
      numbering.replacements[ins.to.index] = result;
      ++numbering.count(GlobalValueNumberingCounter::InstructionsFolded);
    } else if (const Ref operand = simplify_instruction(fn, ins, numbering.widths)) {
      numbering.replacements[ins.to.index] = operand;
      ++numbering.count(GlobalValueNumberingCounter::InstructionsSimplified);
    } else merge(numbering, ins);
  }
}

// Folds a `brif` or `switch` on a known value. A `switch` tests only a temporary, so never give it a constant.
void rewrite_terminator(ValueNumbering &numbering, Block &block) {
  Terminator &terminator = block.terminator;
  Ref value = terminator.arg;
  rewrite_operand(numbering, value, block);
  std::optional<i64> constant = integer_constant(numbering.fn, value);
  // brif tests only for zero, so fold a known-nonzero condition as 1.
  if (terminator.op == TerminatorOp::Brif && is_known_nonzero(numbering, value, block)) constant = 1;
  if (constant && (terminator.op == TerminatorOp::Brif || terminator.op == TerminatorOp::Switch)) {
    // A constant has no class, so take the class of the unresolved operand.
    fold_terminator(terminator, static_cast<u64>(*constant), class_of(numbering.fn, terminator.arg));
    ++numbering.count(GlobalValueNumberingCounter::JumpsFolded);
  } else if (terminator.op != TerminatorOp::Switch || value.kind != RefKind::Con) terminator.arg = value;
}

// Rewrites every operand and terminator, since the walk reaches a loop's parameters before numbering back-edge
// arguments.
void rewrite_uses(ValueNumbering &numbering) {
  for (Block *block : numbering.fn.blocks) {
    const auto rewrite = [&](Ref &arg) { rewrite_operand(numbering, arg, *block); };
    for (Ins &ins : block->ins) for_each_operand(numbering.fn, ins, rewrite);
    rewrite_terminator(numbering, *block);
    for (BlockCall &successor : block->terminator.successors) std::ranges::for_each(successor.args, rewrite);
  }
}

// Moves the definitions needed by reachable blocks out of the newly unreachable ones and into the entry block. Callers
// must pass the reverse postorder from before the folds.
void hoist_needed_definitions(Function &fn, std::span<Block *const> rpo) {
  const bts::DynamicBitset reachable = find_reachable_blocks(fn);
  bts::DynamicBitset needed(fn.tmps.size());
  const auto need = [&](Ref ref) {
    if (ref.is_tmp()) needed.set(ref.index);
  };
  for (const Block *block : fn.blocks)
    if (reachable.test(block->id)) for_each_use(fn, *block, need);
  // One backward pass finds every needed definition, since each precedes its readers in rpo.
  std::vector<Ins> moved;
  for (Block *block : std::views::reverse(rpo)) {
    if (reachable.test(block->id)) continue;
    for (std::size_t i = block->ins.size(); i-- > 0;) {
      Ins &ins = block->ins[i];
      if (!ins.to || !needed.test(ins.to.index) || is_pinned(fn, ins)) continue;
      for_each_operand(fn, ins, need);
      ins.set_location({});
      moved.push_back(ins);
      block->ins.erase(block->ins.begin() + static_cast<std::ptrdiff_t>(i));
    }
  }
  fn.entry()->ins.insert(fn.entry()->ins.end(), moved.rbegin(), moved.rend());
}

} // namespace

void global_value_numbering(Function &fn, const Module &module, PassContext &context) {
  const ControlFlowGraph cfg(fn);
  const DominatorTree dominators(fn, cfg);
  const KnownWidths widths(fn, cfg);
  ValueNumbering numbering{fn, module.subtarget.layout, dominators, widths, std::vector<Ref>(fn.tmps.size())};
  // Reverse postorder visits each definition before its uses.
  for (Block *block : cfg.rpo) {
    if (block != fn.entry()) replace_params(numbering, cfg, *block);
    for (Ins &ins : block->ins) number(numbering, ins, *block);
    record_facts(numbering, cfg, *block);
  }
  // The walk compares some parameters before replacing the values passed to them, so another round finds more.
  bool replaced;
  do {
    replaced = false;
    for (Block *block : cfg.rpo)
      if (block != fn.entry()) replaced |= replace_params(numbering, cfg, *block);
  } while (replaced);
  rewrite_uses(numbering);
  // Hoist last, since moving instructions invalidates the pointers in first_instructions and definitions.
  if (numbering.count(GlobalValueNumberingCounter::JumpsFolded) > 0) {
    hoist_needed_definitions(fn, cfg.rpo);
    remove_unreachable_blocks(fn);
  }
  for (u32 i = 0; i < numbering.counts.size(); ++i)
    context.count(fn, static_cast<GlobalValueNumberingCounter>(first_pass_counter + i), numbering.counts[i]);
}

} // namespace pepp::tc::tac
