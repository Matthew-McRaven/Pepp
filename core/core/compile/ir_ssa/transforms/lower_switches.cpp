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
#include <utility>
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

// Returns true if this many cases, from the lowest value to the highest, are enough and dense enough for a jump table.
bool is_suitable_for_jump_table(std::size_t cases, i64 low, i64 high) {
  return cases >= min_jump_table_entries &&
         cases * 100 >= static_cast<u64>(high - low + 1) * optsize_jump_table_density;
}

// Returns the case indices of each test of the switch. The jump tables come first, in ascending order, then the single
// cases in the order of the switch. Finds the fewest tests with the dynamic program of LLVM's
// SwitchLowering::findJumpTables.
std::vector<std::vector<std::size_t>> find_jump_tables(const Jump &jump, ValueClass cls) {
  const std::size_t n = jump.case_values.size();
  // Each case's sign-extended value and index. Two spellings of a case value can denote one value of the class (e.g.,
  // 65535 and -1 as an i16).
  std::vector<std::pair<i64, std::size_t>> cases(n);
  for (std::size_t i = 0; i < n; ++i) {
    const u64 value = bits::sign_extend(static_cast<u64>(jump.case_values[i]), size_of(cls));
    cases[i] = {static_cast<i64>(value), i};
  }
  std::ranges::sort(cases);

  // tests[i] is the fewest tests for the sorted cases from i on. The first of those tests holds the cases from i to
  // last_element[i].
  std::vector<std::size_t> tests(n + 1, 0), last_element(n);
  for (std::size_t i = n; i-- > 0;) {
    tests[i] = 1 + tests[i + 1];
    last_element[i] = i;
    // A wide class gets no jump table. On a tie, a longer table wins over a shorter one or a comparison.
    if (!is_wide(cls))
      for (std::size_t j = i; j < n; ++j)
        if (is_suitable_for_jump_table(j - i + 1, cases[i].first, cases[j].first) && 1 + tests[j + 1] <= tests[i]) {
          tests[i] = 1 + tests[j + 1];
          last_element[i] = j;
        }
  }

  std::vector<std::vector<std::size_t>> ret;
  std::vector<bool> is_single(n);
  for (std::size_t i = 0; i < n; i = last_element[i] + 1)
    if (last_element[i] == i) is_single[cases[i].second] = true;
    else {
      std::vector<std::size_t> &table = ret.emplace_back();
      for (std::size_t j = i; j <= last_element[i]; ++j) table.push_back(cases[j].second);
    }
  for (std::size_t i = 0; i < n; ++i)
    if (is_single[i]) ret.push_back({i});
  return ret;
}

// Replaces the switch ending the block with a chain of tests, adding a block for each test after the first.
void lower_to_chain(Function &fn, Block &block) {
  const Jump jump = block.jump;
  Block *const default_block = jump.targets.front().block;
  const ValueClass cls = fn.tmps[jump.arg.index].cls;
  const std::vector<std::vector<std::size_t>> tests = find_jump_tables(jump, cls);
  if (tests.empty()) {
    block.jump = {JumpOp::Jump, {}, {BlockCall{default_block}}};
    return;
  }
  const Operation equal{Op::Cmp, Predicate::Eq, data_type_of(cls)};
  Builder builder(fn);
  Block *current = &block;
  for (std::size_t i = 0; i < tests.size(); ++i) {
    Block *const next = i + 1 < tests.size() ? builder.new_block(block.name) : default_block;
    builder.switch_to_block(current);
    const std::size_t first = tests[i].front();
    if (tests[i].size() == 1) {
      builder.place_jump({.op = JumpOp::Brif,
                          .arg = jump.arg,
                          .targets = {jump.targets[first + 1], BlockCall{next}},
                          .comparison = equal,
                          .rhs = builder.get_con(Con{jump.case_values[first]})});
    } else {
      Jump table{.op = JumpOp::Switch, .arg = jump.arg, .targets = {BlockCall{next}}};
      for (const std::size_t index : tests[i]) {
        table.targets.push_back(jump.targets[index + 1]);
        table.case_values.push_back(jump.case_values[index]);
      }
      builder.place_jump(table);
    }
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
      lower_to_chain(fn, *block);
    }
}

} // namespace pepp::tc::ssa
