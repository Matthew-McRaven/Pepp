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
#include "core/compile/backend/pep10/block_placement.hpp"
#include <algorithm>

namespace pepp::tc::backend::pep10 {

namespace {
// Returns true if placing the header after the last block of its loop may save a BR in each iteration.
bool can_rotate(const ssa::Block *header, const ssa::LoopInfo &loops) {
  const auto blocks = loops.blocks(header);
  if (blocks.empty() || header->jump.op != ssa::JumpOp::Brif) return false;
  const ssa::Jump &last_jump = blocks.back()->jump;
  if (last_jump.op != ssa::JumpOp::Jump || last_jump.targets[0].block != header) return false;

  const bool continues_if_true = std::ranges::contains(blocks, header->jump.targets[0].block);
  const bool continues_if_false = std::ranges::contains(blocks, header->jump.targets[1].block);
  if (continues_if_true == continues_if_false) return false;
  // BRC branches only on uge, so a loop continuing on ult needs a BR in either order. This is an estimate, since
  // selection may swap the operands of a comparison.
  const ssa::Predicate needs_br = continues_if_true ? ssa::Predicate::Ult : ssa::Predicate::Uge;
  return !header->jump.has_comparison() || header->jump.comparison.predicate() != needs_br;
}
} // namespace

std::vector<const ssa::Block *> rotate_loops(const ssa::Function &fn, const ssa::LoopInfo &loops) {
  std::vector<const ssa::Block *> ret;
  ret.reserve(fn.blocks.size());
  for (const ssa::Block *block : fn.blocks) {
    // The loop's last block places this header.
    if (can_rotate(block, loops)) continue;
    ret.push_back(block);
    if (block->jump.op != ssa::JumpOp::Jump) continue;
    const ssa::Block *header = block->jump.targets[0].block;
    if (can_rotate(header, loops) && loops.blocks(header).back() == block) ret.push_back(header);
  }
  return ret;
}

} // namespace pepp::tc::backend::pep10
