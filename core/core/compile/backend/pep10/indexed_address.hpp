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
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::backend::pep10 {

// The address of a stack object plus a constant and a variable offset.
struct IndexedAddress {
  ssa::BaseOffset object;
  // In bytes.
  ssa::TmpID index;
  bool operator==(const IndexedAddress &) const = default;
};

// Indexed by TmpID. Set for a pointer with one definition, used only once, as the address of a Load or Store in its
// block. That access can add the index in sx mode instead.
std::vector<std::optional<IndexedAddress>>
find_indexed_addresses(const ssa::Function &fn, const ssa::BaseOffsets &base_offsets, const ssa::UseDefLists &use_defs);

} // namespace pepp::tc::backend::pep10
