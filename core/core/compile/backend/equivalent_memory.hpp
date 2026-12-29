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
#pragma once

#include <optional>
#include <vector>
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/integers.h"

namespace pepp::tc::backend {

// Indexed by TmpID. The source address of each loaded value whose uses can all read the source instead of a copy.
std::vector<std::optional<tac::BaseOffset>> find_equivalent_memory(const tac::Function &fn,
                                                                   const tac::BaseOffsets &base_offsets,
                                                                   const tac::UseDefLists &use_defs,
                                                                   u32 register_size_in_bytes);

} // namespace pepp::tc::backend
