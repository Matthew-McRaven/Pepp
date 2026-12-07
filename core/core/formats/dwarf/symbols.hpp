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
#include <expected>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/die.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace pepp::bts {

// A symbol defined in a compilation unit by a label (Section 3.6), a variable at a fixed address (DW_AT_location,
// Section 4.1 item 4), or a constant (DW_AT_const_value, Section 4.1 item 10).
struct DebugSymbol {
  // Points into .debug_info.
  std::string_view name;
  Tags tag;
  // The address of a label or variable, or the value of a constant.
  u64 value = 0;
  // DW_AT_external (Section 4.1 item 2).
  bool external = false;
  // From DW_AT_decl_line (Section 2.14). 0 if the entry has none.
  u64 line = 0;
};

// The symbols defined in one compilation unit.
struct UnitSymbols {
  // Points into .debug_info.
  std::string_view name;
  std::vector<DebugSymbol> symbols;
};
} // namespace pepp::bts
