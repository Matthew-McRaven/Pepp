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

#include "core/compile/ir_ssa/jump.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::ssa {

namespace {
// Indexed by JumpOp.
constexpr std::array table{
    JumpInfo{JumpOp::None, "", 0},
    JumpInfo{JumpOp::Ret, "ret", 0},
    JumpInfo{JumpOp::Jump, "jump", 1},
    JumpInfo{JumpOp::Brif, "brif", 2},
    JumpInfo{JumpOp::Switch, "switch", 1, true},
    JumpInfo{JumpOp::Trap, "trap", 0},
};
static_assert(bits::in_enum_order(table, &JumpInfo::op));
static_assert(table.size() == std::to_underlying(JumpOp::Trap) + 1u);
} // namespace

const JumpInfo &jump_info(JumpOp op) noexcept { return table[std::to_underlying(op)]; }

std::optional<JumpOp> find_jump_op(std::string_view name) noexcept {
  for (const JumpInfo &info : table)
    if (info.op != JumpOp::None && info.name == name) return info.op;
  return std::nullopt;
}

std::span<const BlockCall> Jump::successors() const noexcept { return targets; }

std::span<BlockCall> Jump::successors() noexcept { return targets; }

const BlockCall &taken_target(const Jump &jump, u64 value, ValueClass cls) {
  const u64 mask = mask_of(cls), condition = value & mask;
  if (jump.op == JumpOp::Brif) return jump.targets[condition != 0 ? 0 : 1];
  else if (jump.op != JumpOp::Switch) throw std::logic_error("taken_target: the jump is neither a brif nor a switch");
  const auto found = std::ranges::find_if(
      jump.case_values, [&](i64 case_value) { return (static_cast<u64>(case_value) & mask) == condition; });
  const auto index = found == jump.case_values.end() ? 0 : 1 + (found - jump.case_values.begin());
  return jump.targets[static_cast<std::size_t>(index)];
}

void fold_jump(Jump &jump, u64 value, ValueClass cls) {
  const BlockCall taken = taken_target(jump, value, cls);
  jump = {JumpOp::Jump, {}, {taken}};
}

} // namespace pepp::tc::ssa
