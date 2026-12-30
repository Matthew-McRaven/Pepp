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

#include <functional>
#include <span>
#include <vector>
#include "core/compile/ir_tac/function.hpp"

namespace pepp::tc::tac {

// Orders parallel copies to run one at a time. Results must differ, and no copy may read its own result.
// The callback may return the same scratch for each cycle.
std::vector<Ins> sequence_copies(std::vector<Ins> pending, const std::function<Ref(ValueClass)> &scratch_for);
// Returns copies that, run one at a time, have the effect of passing these arguments. May add temporaries.
std::vector<Ins> sequence_copies(Function &fn, std::span<const TmpID> params, std::span<const Ref> args);

// Replaces block parameters by copies on each edge, adding a block to an edge if neither end can hold them. Keeps the
// parameters of the entry block. The callback returns the sequenced copies of one edge.
void replace_block_params(Function &fn,
                          const std::function<std::vector<Ins>(const Block &pred, const BlockCall &)> &copies_for);

} // namespace pepp::tc::tac
