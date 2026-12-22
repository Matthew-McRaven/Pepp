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

#include "core/compile/ir_ssa/transforms/build_ssa.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominance_frontier.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::ssa {

namespace {
// Indexed by BuildSSACounter minus first_pass_counter.
constexpr std::array<std::string_view, 1> counter_names{"block_params_inserted"};
static_assert(counter_names.size() == std::to_underlying(BuildSSACounter::Count) - first_pass_counter,
              "build_ssa: name every BuildSSACounter");

// One SSA name on a temporary's stack.
struct Name {
  Ref ref;
  const Block *block = nullptr;
  // The index of the name under this one on the same temporary's stack, or zero.
  u32 up = 0;
};

// The renaming state of a function.
struct Renaming {
  Renaming(Function &fn, const DominatorTree &tree)
      : fn(fn), tree(tree), builder(fn), originals(fn.tmps.size()), heads(fn.tmps.size()) {}

  // Returns the temporary renamed by the walk of the dominator tree, for its own Ref or an SSA name pushed on its
  // stack. Otherwise returns null.
  TmpID original_of(Ref ref) const {
    return ref.is_tmp() && ref.index < originals.size() ? originals[ref.index] : TmpID{};
  }

  Function &fn;
  const DominatorTree &tree;
  Builder builder;
  // Indexed by TmpID. Maps each renamed temporary, and each SSA name pushed on its stack, to that temporary. Other
  // entries, including those of the names of dead definitions, are null or past the end.
  std::vector<TmpID> originals;
  // Indexed by TmpID. The top of each temporary's stack, as an index into `names`. Zero marks an empty stack.
  std::vector<u32> heads;
  // One stack per renamed temporary, linked through Name::up. Entry 0 is unused.
  std::vector<Name> names{Name{}};
  u64 params_inserted = 0;
};

Ref make_ssa_name(Renaming &renaming, TmpID original) {
  // Copy the entry, since new_tmp() may reallocate the table.
  const Tmp tmp = renaming.fn.tmps[original.value];
  return renaming.builder.new_tmp(tmp.cls, tmp.name);
}

// Returns an error for each temporary read before any definition on some path.
std::vector<VerifierError> find_uninitialized(const Function &fn, const Module &module, const Liveness &liveness) {
  DynamicBitset uninitialized = liveness.live_in(fn.start());
  // live_in() includes a block's parameters, but entering the function defines those of the start block.
  for (const TmpID param : fn.start()->params) uninitialized.reset(param.value);
  NameState names(fn, module);
  std::vector<VerifierError> ret;
  for (const std::size_t id : uninitialized.set_bits())
    ret.push_back({.code = VerifierErrorCode::Value_Uninitialized,
                   .argument = std::string(names.tmp(TmpID{static_cast<u32>(id)}))});
  return ret;
}

// Returns true if a parameter or instruction of the block defines the temporary.
bool defines(const Block &block, TmpID tmp) {
  return std::ranges::contains(block.params, tmp) || std::ranges::contains(block.ins, Ref::tmp(tmp), &Ins::to);
}

// Gives each definition of the temporary in the block an SSA name, and rewrites the reads following it to use the name.
// Callers must pass a temporary dead at the end of the block.
void rename_dead_defs(Renaming &renaming, Block &block, TmpID tmp) {
  const Ref original = Ref::tmp(tmp);
  // The SSA name of the latest definition, or null.
  Ref latest;
  for (TmpID &param : block.params)
    if (param == tmp) {
      latest = make_ssa_name(renaming, tmp);
      param = latest.tmp_id();
    }
  for (Ins &ins : block.ins) {
    if (latest)
      for_each_operand(renaming.fn, ins, [&](Ref &arg) {
        if (arg == original) arg = latest;
      });
    if (ins.to == original) ins.to = latest = make_ssa_name(renaming, tmp);
  }
  // Jump arguments are live out, so only a condition or returned value can read a dead definition.
  if (latest && block.jump.arg == original) block.jump.arg = latest;
}

// Gives each definition dead at the end of its block an SSA name. For the other definitions, appends a parameter
// wherever the temporary is live on entry in the iterated dominance frontier of their blocks.
void insert_block_params(Renaming &renaming, const UseDefLists &lists, const Liveness &liveness,
                         const DominanceFrontier &frontiers) {
  Function &fn = renaming.fn;
  const auto tmp_count = static_cast<u32>(fn.tmps.size());
  for (u32 id = 1; id < tmp_count; ++id) {
    const TmpID tmp{id};
    // find_uninitialized() reported nothing, so a single definition dominates every read.
    if (lists.def_count(tmp) <= 1) continue;
    // Blocks where a definition is live out.
    DynamicBitset def_blocks(fn.blocks.size());
    // Blocks that take the temporary as a parameter, and blocks already tested as joins.
    DynamicBitset visited(fn.blocks.size());
    std::vector<const Block *> worklist;
    for (Block *block : fn.blocks) {
      // A block that already takes the temporary as a parameter needs no second one.
      if (std::ranges::contains(block->params, tmp)) visited.set(block->id);
      if (!defines(*block, tmp)) continue;
      else if (liveness.live_out(block).test(id)) {
        def_blocks.set(block->id);
        worklist.push_back(block);
      } else rename_dead_defs(renaming, *block, tmp);
    }
    if (!worklist.empty()) renaming.originals[id] = tmp;
    while (!worklist.empty()) {
      const Block *block = worklist.back();
      worklist.pop_back();
      for (Block *join : frontiers.find(block)) {
        if (visited.test(join->id)) continue;
        visited.set(join->id);
        if (!liveness.live_in(join).test(id)) continue;
        renaming.builder.append_block_param(join, Ref::tmp(tmp));
        ++renaming.params_inserted;
        if (!def_blocks.test(join->id)) worklist.push_back(join);
      }
    }
  }
}

// If the Ref defines a renamed temporary, replaces it with an SSA name and pushes the name onto its stack.
void rename_def(Renaming &renaming, Ref &def, const Block &block) {
  const TmpID original = renaming.original_of(def);
  if (!original) return;
  def = make_ssa_name(renaming, original);
  renaming.originals.resize(renaming.fn.tmps.size());
  renaming.originals[def.index] = original;
  renaming.names.push_back({def, &block, renaming.heads[original.value]});
  renaming.heads[original.value] = static_cast<u32>(renaming.names.size() - 1);
}

// Returns the latest SSA name of the temporary defined in a dominator of the block. Discards the names whose blocks do
// not dominate it, so callers must visit blocks in preorder of the dominator tree. If no dominator defines the
// temporary, throws std::logic_error.
Ref reaching_def(Renaming &renaming, TmpID original, const Block &block) {
  u32 &head = renaming.heads[original.value];
  while (head && !renaming.tree.dominates(renaming.names[head].block, &block)) head = renaming.names[head].up;
  if (!head) throw std::logic_error("build_ssa: no definition reaches a read");
  return renaming.names[head].ref;
}

void rename_use(Renaming &renaming, Ref &use, const Block &block) {
  if (const TmpID original = renaming.original_of(use)) use = reaching_def(renaming, original, block);
}

// Renames the definitions and reads of the block, then passes an argument to each parameter appended to a successor.
// The counts, indexed by Block::id, give the number of parameters of each block before the pass.
void rename_block(Renaming &renaming, Block &block, std::span<const std::size_t> input_param_counts) {
  for (TmpID &param : block.params) {
    Ref def = Ref::tmp(param);
    rename_def(renaming, def, block);
    param = def.tmp_id();
  }
  for (Ins &ins : block.ins) {
    for_each_operand(renaming.fn, ins, [&](Ref &arg) { rename_use(renaming, arg, block); });
    rename_def(renaming, ins.to, block);
  }
  rename_use(renaming, block.jump.arg, block);
  const std::span<BlockCall> successors = block.jump.successors();
  for (BlockCall &target : successors)
    for (Ref &arg : target.args) rename_use(renaming, arg, block);
  // Each target takes its own arguments, even if a brif lists one block twice.
  for (std::size_t i = 0; i < successors.size(); ++i) {
    const Block *to = successors[i].block;
    for (const TmpID param : std::span(to->params).subspan(input_param_counts[to->id])) {
      const TmpID original = renaming.original_of(Ref::tmp(param));
      renaming.builder.append_argument(&block, i, reaching_def(renaming, original, block));
    }
  }
}
} // namespace

std::string_view build_ssa_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

std::vector<VerifierError> build_ssa(Function &fn, const Module &module, PassContext *context) {
  remove_unreachable_blocks(fn);
  if (fn.blocks.empty()) return {};
  const ControlFlowGraph cfg(fn);
  const DominatorTree tree(fn, cfg);
  const DominanceFrontier frontiers(fn, cfg, tree);
  const Liveness liveness(fn, cfg);
  std::vector<VerifierError> errors = find_uninitialized(fn, module, liveness);
  if (!errors.empty()) return errors;
  const UseDefLists lists(fn);
  std::vector<std::size_t> input_param_counts;
  for (const Block *block : fn.blocks) input_param_counts.push_back(block->params.size());

  Renaming renaming(fn, tree);
  insert_block_params(renaming, lists, liveness, frontiers);
  // Walk the dominator tree in preorder on an explicit stack, since recursion depth grows with the height of the tree.
  std::vector<Block *> stack{fn.start()};
  while (!stack.empty()) {
    Block *block = stack.back();
    stack.pop_back();
    rename_block(renaming, *block, input_param_counts);
    const std::span<Block *const> children = tree.children(block);
    stack.insert(stack.end(), children.rbegin(), children.rend());
  }
  if (context) context->count(fn, std::to_underlying(BuildSSACounter::BlockParamsInserted), renaming.params_inserted);
  return {};
}

} // namespace pepp::tc::ssa
