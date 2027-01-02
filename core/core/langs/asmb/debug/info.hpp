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
#include <vector>
#include "core/formats/elf/packed_elf.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug/line.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc {
struct InlineMacroDefinition;
}

namespace pepp::core::symbol {
class SymbolTable;
}

namespace pepp::tc::asmb {
// Returns the source's line table in section offsets. If debug info is on, also fills the DWARF sections.
std::vector<pepp::bts::LineRow> write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size,
                                                 u32 address_relocation, u32 offset_relocation,
                                                 const std::vector<Section> &prog, const AddressTable &addrs,
                                                 const pepp::core::symbol::SymbolTable &table,
                                                 bits::span<const Listing> listings, const DebugLineFiles &files = {},
                                                 const std::vector<const InlineMacroDefinition *> &macros = {});

} // namespace pepp::tc::asmb
