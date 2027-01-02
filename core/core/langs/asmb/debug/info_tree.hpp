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
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/dwarf/die_tree.hpp"
#include "core/langs/asmb/debug/line.hpp"
#include "core/langs/asmb/debug/sized_function.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc::asmb::detail {
// Fills in offsets, sections, sizes, file numbers and block ranges. Omits attributes of unplaced symbols and objects.
pepp::bts::DebugInfoTree resolve_values(pepp::bts::DebugInfoTree tree, const pepp::core::symbol::SymbolTable &table,
                                        bits::span<const SizedFunction> functions, DebugFileTable &file_table);
} // namespace pepp::tc::asmb::detail
