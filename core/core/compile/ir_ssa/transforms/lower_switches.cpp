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
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::ssa {
namespace {

// LLVM's min-jump-table-entries and optsize-jump-table-density (percent).
constexpr std::size_t min_jump_table_entries = 4;
constexpr u64 optsize_jump_table_density = 40;

void drop_default_cases(Terminator &terminator) {
  std::size_t kept = 0;
  for (std::size_t i = 0; i < terminator.case_values.size(); ++i)
    if (terminator.successors[i + 1].block != terminator.successors.front().block) {
      terminator.case_values[kept] = terminator.case_values[i];
      terminator.successors[++kept] = terminator.successors[i + 1];
    }
  terminator.case_values.resize(kept);
  terminator.successors.resize(kept + 1);
}

bool is_suitable_for_jump_table(std::size_t cases, i64 low, i64 high) {
  return cases >= min_jump_table_entries &&
         cases * 100 >= static_cast<u64>(high - low + 1) * optsize_jump_table_density;
}

// Returns the case indices of each test of the switch, jump tables first and then single cases in switch order.
std::vector<std::vector<std::size_t>> find_jump_tables(const Terminator &terminator, ValueClass cls) {
  const std::size_t n = terminator.case_values.size();
  // Each case's sign-extended value and index. Two spellings of a case value can denote one value of the class (e.g.,
  // 65535 and -1 as an i16).
  std::vector<std::pair<i64, std::size_t>> cases(n);
  for (std::size_t i = 0; i < n; ++i) cases[i] = {sign_extend(static_cast<u64>(terminator.case_values[i]), cls), i};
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
  bts::DynamicBitset is_single(n);
  for (std::size_t i = 0; i < n; i = last_element[i] + 1)
    if (last_element[i] == i) is_single.set(cases[i].second);
    else {
      std::vector<std::size_t> &table = ret.emplace_back();
      for (std::size_t j = i; j <= last_element[i]; ++j) table.push_back(cases[j].second);
    }
  for (std::size_t i = 0; i < n; ++i)
    if (is_single.test(i)) ret.push_back({i});
  return ret;
}

// Adds a block for each test after the first.
void lower_to_chain(Function &fn, Block &block) {
  const Terminator terminator = block.terminator;
  Block *const default_block = terminator.successors.front().block;
  const ValueClass cls = fn.tmps[terminator.arg.index].cls;
  const std::vector<std::vector<std::size_t>> tests = find_jump_tables(terminator, cls);
  if (tests.empty()) {
    block.terminator = {TerminatorOp::Jump, {}, {BlockCall{default_block}}};
    return;
  }
  const Operation equal{Opcode::Cmp, Predicate::Eq, data_type_of(cls)};
  Builder builder(fn);
  Block *current = &block;
  for (std::size_t i = 0; i < tests.size(); ++i) {
    Block *const next = i + 1 < tests.size() ? fn.new_block(block.name) : default_block;
    builder.switch_to_block(current);
    const std::size_t first = tests[i].front();
    if (tests[i].size() == 1) {
      builder.place_terminator({.op = TerminatorOp::Brif,
                                .arg = terminator.arg,
                                .successors = {terminator.successors[first + 1], BlockCall{next}},
                                .comparison = equal,
                                .rhs = fn.get_con(Con{terminator.case_values[first]})});
    } else {
      Terminator table{.op = TerminatorOp::Switch, .arg = terminator.arg, .successors = {BlockCall{next}}};
      for (const std::size_t index : tests[i]) {
        table.successors.push_back(terminator.successors[index + 1]);
        table.case_values.push_back(terminator.case_values[index]);
      }
      builder.place_terminator(table);
    }
    current = next;
  }
}

} // namespace

void lower_switches(Function &fn) {
  // Iterate over a copy, since adding a block invalidates iterators into fn.blocks.
  const std::vector<Block *> blocks = fn.blocks;
  for (Block *block : blocks)
    if (block->terminator.op == TerminatorOp::Switch) {
      drop_default_cases(block->terminator);
      lower_to_chain(fn, *block);
    }
}

} // namespace pepp::tc::ssa
