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

#include "core/compile/ssa/jump.hpp"
#include <array>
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

std::span<const BlockCall> Jump::successors() const noexcept {
  return std::span<const BlockCall>{targets}.first(jump_info(op).target_count);
}

std::span<BlockCall> Jump::successors() noexcept {
  return std::span<BlockCall>{targets}.first(jump_info(op).target_count);
}

} // namespace pepp::tc::ssa
