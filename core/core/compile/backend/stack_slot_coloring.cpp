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

#include "core/compile/backend/stack_slot_coloring.hpp"
#include <algorithm>
#include <utility>
#include "core/compile/regalloc/conflict_graph.hpp"
#include "core/ds/graph/chaitin_coloring.hpp"

namespace pepp::tc::backend {

std::vector<std::vector<tac::TmpID>> color_slots(const tac::Function &fn, const regalloc::InstructionCFG &cfg,
                                                 const regalloc::InstructionLiveness &liveness,
                                                 const tac::LoopInfo &loops, std::span<const tac::TmpID> tmps) {
  // Group by size, since selection may store one word of a result before it reads the next word of an operand.
  std::vector<std::pair<u32, std::vector<tac::TmpID>>> groups;
  for (const tac::TmpID tmp : tmps) {
    const u32 size = tac::size_of(fn.tmps[tmp.value].cls);
    auto group = std::ranges::lower_bound(groups, size, {}, [](const auto &entry) { return entry.first; });
    if (group == groups.end() || group->first != size) group = groups.insert(group, {size, {}});
    group->second.push_back(tmp);
  }

  std::vector<std::vector<tac::TmpID>> ret;
  for (const auto &[size, group] : groups) {
    const std::vector<u32> colors = bts::chaitin_coloring(regalloc::build_tmp_conflict_graph(fn, cfg, liveness, group),
                                                          regalloc::find_copy_hints(fn, loops, group));
    const std::size_t first_slot = ret.size();
    ret.resize(first_slot + std::ranges::max(colors) + 1);
    for (std::size_t i = 0; i < group.size(); ++i) ret[first_slot + colors[i]].push_back(group[i]);
  }
  return ret;
}

} // namespace pepp::tc::backend
