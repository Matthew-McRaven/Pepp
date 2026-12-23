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

#include "core/compile/ir_ssa/transforms/lower_switches.hpp"
#include <algorithm>
#include <ranges>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

// LLVM's min-jump-table-entries, and its optsize-jump-table-density for code size, in percent.
constexpr std::size_t min_jump_table_entries = 4;
constexpr u64 optsize_jump_table_density = 40;

// Removes the cases of a switch that go to its default block.
void drop_default_cases(Jump &jump) {
  std::size_t kept = 0;
  for (std::size_t i = 0; i < jump.case_values.size(); ++i)
    if (jump.targets[i + 1].block != jump.targets.front().block) {
      jump.case_values[kept] = jump.case_values[i];
      jump.targets[++kept] = jump.targets[i + 1];
    }
  jump.case_values.resize(kept);
  jump.targets.resize(kept + 1);
}

// Returns true if the switch is suitable for a jump table, with a value that is not wide and enough dense cases.
bool is_suitable_for_jump_table(const Jump &jump, ValueClass cls) {
  const std::size_t cases = jump.case_values.size();
  if (is_wide(cls) || cases < min_jump_table_entries) return false;
  // Two spellings of a case value can denote one value of the class (e.g., 65535 and -1 as an i16).
  const auto signed_value = [&](i64 value) {
    return static_cast<i64>(bits::sign_extend(static_cast<u64>(value), size_of(cls)));
  };
  const auto [low, high] = std::ranges::minmax(jump.case_values | std::views::transform(signed_value));
  return cases * 100 >= static_cast<u64>(high - low + 1) * optsize_jump_table_density;
}

// Replaces the switch ending the block with a chain of comparisons, adding a block for each case after the first.
void lower_to_chain(Function &fn, Block &block, ValueClass cls) {
  const Jump jump = block.jump;
  Block *const default_block = jump.targets.front().block;
  if (jump.case_values.empty()) {
    block.jump = {JumpOp::Jump, {}, {BlockCall{default_block}}};
    return;
  }
  const Operation equal{Op::Cmp, Predicate::Eq, data_type_of(cls)};
  Builder builder(fn);
  Block *current = &block;
  for (std::size_t i = 0; i < jump.case_values.size(); ++i) {
    Block *const next = i + 1 < jump.case_values.size() ? builder.new_block(block.name) : default_block;
    builder.switch_to_block(current);
    builder.place_jump({.op = JumpOp::Brif,
                        .arg = jump.arg,
                        .targets = {jump.targets[i + 1], BlockCall{next}},
                        .comparison = equal,
                        .rhs = builder.get_con(Con{jump.case_values[i]})});
    current = next;
  }
}

} // namespace

void lower_switches(Function &fn) {
  // Iterate over a copy, since adding a block invalidates iterators into fn.blocks.
  const std::vector<Block *> blocks = fn.blocks;
  for (Block *block : blocks)
    if (block->jump.op == JumpOp::Switch) {
      drop_default_cases(block->jump);
      const ValueClass cls = fn.tmps[block->jump.arg.index].cls;
      if (!is_suitable_for_jump_table(block->jump, cls)) lower_to_chain(fn, *block, cls);
    }
}

} // namespace pepp::tc::ssa
