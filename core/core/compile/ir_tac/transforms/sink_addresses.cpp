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

#include "core/compile/ir_tac/transforms/sink_addresses.hpp"
#include <optional>
#include <vector>
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/compile/ir_tac/memory_access.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/target/target_transform_info.hpp"

namespace pepp::tc::tac {
namespace {

struct Analyses {
  explicit Analyses(const Function &fn) : cfg(fn), use_defs(fn), base_offsets(fn, cfg, use_defs), loops(fn, cfg) {}
  ControlFlowGraph cfg;
  UseDefLists use_defs;
  BaseOffsets base_offsets;
  LoopInfo loops;
};

// Returns the element's address and the addresses a constant away from it, or nothing if we keep their definitions.
std::vector<TmpID> find_sinkable_addresses(const Analyses &analyses, const TargetTransformInfo &target, TmpID element) {
  const auto &[cfg, use_defs, base_offsets, loops] = analyses;
  const u32 word_bytes = size_of(use_defs.def_ins(element)->cls);
  std::vector<TmpID> ret{element};
  float stored_cost = 0, sunk_cost = 0;
  for (std::size_t i = 0; i < ret.size(); ++i) {
    const TmpID address = ret[i];
    const auto weight = static_cast<float>(loops.loop_weight(use_defs.def_block(address)));
    stored_cost += weight * (address == element ? target.element_address_cost : target.constant_offset_cost);
    for (const Use &use : use_defs.uses(address)) {
      const Ins *user = use.point.ins();
      if (!user) return {};
      else if (is_load_or_store_at(*user, address)) {
        // A wider access loads X with either the address or the index, so count neither.
        if (load_store_size(*user) <= word_bytes)
          sunk_cost += static_cast<float>(loops.loop_weight(use.point.block)) * target.index_load_cost;
      } else if (user->to && base_tmp(*base_offsets.resolve(user->to)) == element) ret.push_back(user->to.tmp_id());
      else return {};
    }
  }
  return sunk_cost < stored_cost ? ret : std::vector<TmpID>{};
}

// Indexed by TmpID. Set for each address to compute again before its loads and stores.
std::vector<std::optional<IndexedAddress>> find_sunk_addresses(const Function &fn, const TargetTransformInfo &target) {
  const Analyses analyses(fn);
  std::vector<std::optional<IndexedAddress>> ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (const auto indexed = indexed_address(ins, analyses.base_offsets); indexed && base_tmp(indexed->known_address))
        for (const TmpID address : find_sinkable_addresses(analyses, target, ins.to.tmp_id())) {
          ret[address.value] = indexed;
          ret[address.value]->known_address.offset += analyses.base_offsets.resolve(Ref::tmp(address))->offset;
        }
  return ret;
}

} // namespace

void sink_addresses(Function &fn, const Module &module, PassContext &) {
  const std::vector<std::optional<IndexedAddress>> sunk =
      find_sunk_addresses(fn, find_target_transform_info(module.subtarget));
  Builder builder(fn);
  rewrite_instructions(fn, builder, [&](Ins &ins) {
    if (ins.to && sunk[ins.to.index]) return;
    else if (ins.op.opcode == Opcode::Load || ins.op.opcode == Opcode::Store) {
      Ref &address = ins.args[address_operand(ins.op.opcode)];
      if (address.is_tmp() && sunk[address.index]) {
        const auto &[object, index] = *sunk[address.index];
        const ValueClass pointer = fn.tmps[address.index].cls;
        const Ref base = builder.append_offset_address(pointer, Ref::tmp(base_tmp(object)), object.offset);
        address = builder.append_instruction(Operation{Opcode::Add}, pointer, {base, Ref::tmp(index)});
      }
    }
    builder.append_instruction(ins);
  });
}

} // namespace pepp::tc::tac
