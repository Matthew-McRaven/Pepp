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

#include "core/compile/ir_ssa/transforms/sink_addresses.hpp"
#include <optional>
#include <vector>
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"

namespace pepp::tc::ssa {
namespace {

// Costs, counted in Pep/10 instructions.
constexpr float element_address_cost = 4, constant_offset_cost = 3, index_load_cost = 1;

// Returns true for a load or store through the address, unless a store also writes the address to memory.
bool is_load_or_store_at(const Ins &ins, TmpID address) {
  if (ins.op.op != Op::Load && ins.op.op != Op::Store) return false;
  const std::size_t operand = address_operand(ins.op.op);
  return ins.args[operand] == Ref::tmp(address) && ins.args[1 - operand] != Ref::tmp(address);
}

struct Analyses {
  explicit Analyses(const Function &fn) : cfg(fn), use_defs(fn), base_offsets(fn, cfg, use_defs), loops(fn, cfg) {}
  ControlFlowGraph cfg;
  UseDefLists use_defs;
  BaseOffsets base_offsets;
  LoopInfo loops;
};

// Returns the element's address and the addresses a constant away from it, or nothing if we keep their definitions.
std::vector<TmpID> find_sinkable_addresses(const Analyses &analyses, TmpID element) {
  const auto &[cfg, use_defs, base_offsets, loops] = analyses;
  const u32 word_bytes = size_of(use_defs.def_ins(element)->cls);
  std::vector<TmpID> ret{element};
  float stored_cost = 0, sunk_cost = 0;
  for (std::size_t i = 0; i < ret.size(); ++i) {
    const TmpID address = ret[i];
    const auto weight = static_cast<float>(loops.loop_weight(use_defs.def_block(address)));
    stored_cost += weight * (address == element ? element_address_cost : constant_offset_cost);
    for (const Use &use : use_defs.uses(address)) {
      const Ins *user = use.point.ins();
      if (!user) return {};
      else if (is_load_or_store_at(*user, address)) {
        // A wider access loads X with either the address or the index, so count neither.
        if (load_store_size(*user) <= word_bytes)
          sunk_cost += static_cast<float>(loops.loop_weight(use.point.block)) * index_load_cost;
      } else if (user->to && base_tmp(*base_offsets.resolve(user->to)) == element) ret.push_back(user->to.tmp_id());
      else return {};
    }
  }
  return sunk_cost < stored_cost ? ret : std::vector<TmpID>{};
}

// Indexed by TmpID. Set for each address to compute again before its loads and stores.
std::vector<std::optional<IndexedAddress>> find_sunk_addresses(const Function &fn) {
  const Analyses analyses(fn);
  std::vector<std::optional<IndexedAddress>> ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (const auto indexed = indexed_address(ins, analyses.base_offsets))
        for (const TmpID address : find_sinkable_addresses(analyses, ins.to.tmp_id())) {
          ret[address.value] = indexed;
          ret[address.value]->object.offset += analyses.base_offsets.resolve(Ref::tmp(address))->offset;
        }
  return ret;
}

} // namespace

void sink_addresses(Function &fn) {
  const std::vector<std::optional<IndexedAddress>> sunk = find_sunk_addresses(fn);
  Builder builder(fn);
  rewrite_instructions(fn, builder, [&](Ins &ins) {
    if (ins.to && sunk[ins.to.index]) return;
    else if (ins.op.op == Op::Load || ins.op.op == Op::Store) {
      Ref &address = ins.args[address_operand(ins.op.op)];
      if (address.is_tmp() && sunk[address.index]) {
        const auto &[object, index] = *sunk[address.index];
        const ValueClass pointer = fn.tmps[address.index].cls;
        const Ref base = builder.place_offset_address(pointer, Ref::tmp(base_tmp(object)), object.offset);
        address = builder.place(Operation{Op::Add}, pointer, {base, Ref::tmp(index)});
      }
    }
    builder.place(ins);
  });
}

} // namespace pepp::tc::ssa
