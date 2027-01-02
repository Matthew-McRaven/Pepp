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

#include "core/compile/ir_tac/terminator.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {

namespace {
// Indexed by TerminatorOp.
constexpr std::array table{
    TerminatorInfo{TerminatorOp::None, "", 0},
    TerminatorInfo{TerminatorOp::Ret, "ret", 0},
    TerminatorInfo{TerminatorOp::Jump, "jump", 1},
    TerminatorInfo{TerminatorOp::Brif, "brif", 2},
    TerminatorInfo{TerminatorOp::Switch, "switch", 1, true},
    TerminatorInfo{TerminatorOp::Trap, "trap", 0},
};
static_assert(bits::in_enum_order(table, &TerminatorInfo::op));
static_assert(table.size() == std::to_underlying(TerminatorOp::Trap) + 1u);
} // namespace

const TerminatorInfo &terminator_info(TerminatorOp op) noexcept { return table[std::to_underlying(op)]; }

std::optional<TerminatorOp> find_terminator_op(std::string_view name) noexcept {
  for (const TerminatorInfo &info : table)
    if (info.op != TerminatorOp::None && info.name == name) return info.op;
  return std::nullopt;
}

const BlockCall &taken_successor(const Terminator &terminator, u64 value, ValueClass cls) {
  const u64 mask = mask_of(cls), condition = value & mask;
  if (terminator.op == TerminatorOp::Brif) return terminator.successors[condition != 0 ? 0 : 1];
  else if (terminator.op != TerminatorOp::Switch)
    throw std::logic_error("taken_successor: the terminator is neither a brif nor a switch");
  const auto found = std::ranges::find_if(
      terminator.case_values, [&](i64 case_value) { return (static_cast<u64>(case_value) & mask) == condition; });
  const auto index = found == terminator.case_values.end() ? 0 : 1 + (found - terminator.case_values.begin());
  return terminator.successors[static_cast<std::size_t>(index)];
}

void replace_with_jump(Terminator &terminator, BlockCall successor) {
  terminator = {.op = TerminatorOp::Jump, .successors = {std::move(successor)}, .location = terminator.location};
}

void fold_terminator(Terminator &terminator, u64 value, ValueClass cls) {
  replace_with_jump(terminator, taken_successor(terminator, value, cls));
}

} // namespace pepp::tc::tac
