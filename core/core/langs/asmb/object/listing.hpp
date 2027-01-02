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
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_access_headers.hpp"
#include "core/integers.h"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/object/elf_output.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc::asmb {

// The listings an assembly can produce.
enum class ListingKind : u8 {
  Assembler,
  Hex,
  Binary,
};

struct ListingStyle {
  u8 address_width;
  // Spaces between the address and object code columns.
  u8 address_gap;
  u32 bytes_per_row;
};

// One listing of an assembly. Addresses and object code come from the ELF when it is formatted.
struct Listing {
  ListingKind kind;
  ListingStyle style;
  // The DW_AT_name of the listing's line table. Each listing needs a distinct name.
  std::string file;
  // Each listed line's text, excluding object-code continuations.
  std::vector<std::string> text;
  // The listing's line table, sorted by line. The number is also 1-based and accounts for object code continuation
  // lines.
  std::vector<pepp::bts::LineRow> rows;
};

// Formats one line's source column.
using ListingFormatter = std::function<std::string(const MachineIR &)>;

// Lay out a listing of source_order
Listing layout_listing(ListingKind kind, ListingStyle style, std::string file,
                       std::span<MachineIR *const> source_order, const AddressTable &addresses,
                       const ListingFormatter &format);

// Format a listing, reading each line's object code from elf. Fails on mismatches between the line table and text.
std::expected<std::vector<std::string>, std::string> format_listing(const pepp::bts::AnyInputElf &elf,
                                                                    const Listing &listing);
// Format a listing, using rows as the line table rather than the listing's own.
std::expected<std::vector<std::string>, std::string>
format_listing(const pepp::bts::AnyInputElf &elf, bits::span<const pepp::bts::LineRow> rows, const Listing &listing);

} // namespace pepp::tc::asmb
