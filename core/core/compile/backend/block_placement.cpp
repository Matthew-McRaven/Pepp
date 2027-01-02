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
#include "core/compile/backend/block_placement.hpp"
#include <algorithm>
#include <optional>

namespace pepp::tc::backend {

namespace {
// Returns true if placing the header after the last block of its loop may save an unconditional branch per iteration.
bool can_rotate(const tac::Block *header, const tac::LoopInfo &loops,
                const std::function<bool(tac::Predicate)> &is_predicate_legal) {
  const auto blocks = loops.blocks(header);
  if (blocks.empty() || header->terminator.op != tac::TerminatorOp::Brif) return false;
  const tac::Terminator &last_terminator = blocks.back()->terminator;
  if (last_terminator.op != tac::TerminatorOp::Jump || last_terminator.successors[0].block != header) return false;

  const bool continues_if_true = std::ranges::contains(blocks, header->terminator.successors[0].block);
  const bool continues_if_false = std::ranges::contains(blocks, header->terminator.successors[1].block);
  if (continues_if_true == continues_if_false) return false;
  else if (!header->terminator.has_comparison()) return true;
  // A loop continuing on an illegal predicate needs an unconditional branch in either order.
  const tac::Predicate predicate = header->terminator.comparison.predicate();
  const std::optional<tac::Predicate> continues_on = continues_if_true ? predicate : tac::inverse_predicate(predicate);
  return !continues_on || is_predicate_legal(*continues_on);
}
} // namespace

std::vector<const tac::Block *> rotate_loops(const tac::Function &fn, const tac::LoopInfo &loops,
                                             const std::function<bool(tac::Predicate)> &is_predicate_legal) {
  std::vector<const tac::Block *> ret;
  ret.reserve(fn.blocks.size());
  for (const tac::Block *block : fn.blocks) {
    // The loop's last block places this header.
    if (can_rotate(block, loops, is_predicate_legal)) continue;
    ret.push_back(block);
    if (block->terminator.op != tac::TerminatorOp::Jump) continue;
    const tac::Block *header = block->terminator.successors[0].block;
    if (can_rotate(header, loops, is_predicate_legal) && loops.blocks(header).back() == block) ret.push_back(header);
  }
  return ret;
}

} // namespace pepp::tc::backend
