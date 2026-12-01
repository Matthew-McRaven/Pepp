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
#include <algorithm>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_access_headers.hpp"
#include "core/integers.h"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc {

// The listings an assembly can produce.
enum class ListingKind : u8 {
  Assembler,
};

// A listing's rows before addresses and object code are filled in, which come from the ELF.
struct ListingLayout {
  // Source-column text of each listed line, excluding object-code continuations.
  std::vector<std::string> text;
  // Each listed line's first printed row, 0-based. Continuation rows are not stored, but their impacts on subsequent
  // line numbering is accounted for.
  IR2ListingLineMap rows;
};

// Formats one line's source column.
using ListingFormatter = std::function<std::string(const LinearIR &)>;

namespace detail {
template <typename Address>
ListingLayout layout_listing(const IRProgram &source_order, const IRMemoryAddressTable<Address> &addresses,
                             u32 bytes_per_line, const ListingFormatter &format, bool omit_comment_lines) {
  ListingLayout ret;
  u32 row = 0;
  for (const auto &line : source_order) {
    if (hidden_from_listing(*line)) continue;
    if (omit_comment_lines && line->type() == CommentLine::TYPE) continue;
    ret.rows.container.emplace_back(IR2ListingLinePair{line.get(), row});
    ret.text.emplace_back(format(*line));
    const auto it = addresses.find(line.get());
    const u64 size = it == addresses.cend() || object_code_suppressed(*line) ? 0 : it->second.size;
    // The first row always prints, even without object code. Each further row continues the object code.
    row += std::max<u64>(1, (size + bytes_per_line - 1) / bytes_per_line);
  }
  std::sort(ret.rows.container.begin(), ret.rows.container.end(), IR2ListingLineComparator{});
  return ret;
}
} // namespace detail

// Create a source listing
template <typename Address>
ListingLayout layout_listing(const IRProgram &source_order, const IRMemoryAddressTable<Address> &addresses,
                             u32 bytes_per_line, const ListingFormatter &format) {
  return detail::layout_listing(source_order, addresses, bytes_per_line, format, false);
}

// Create a pepb/peph listing, which only includes the (address, object code, comments) for each line.
template <typename Address>
ListingLayout layout_object_listing(const IRProgram &source_order, const IRMemoryAddressTable<Address> &addresses,
                                    u32 bytes_per_line) {
  const auto comment = [](const LinearIR &line) {
    const auto *attr = line.typed_attribute<Comment>();
    return attr ? attr->value : std::string();
  };
  return detail::layout_listing(source_order, addresses, bytes_per_line, comment, true);
}

struct ListingStyle {
  u8 address_width;
  u32 bytes_per_row;
};

// Type to format a line's columns of (address, object code, source code). Lines without code have no address.
using ListingRowFormatter =
    std::function<std::vector<std::string>(std::optional<u64>, bits::span<const u8>, std::string_view)>;
// Returns a formatter that places the address and object code columns before the text, and continues object code
// onto further rows.
ListingRowFormatter source_listing_rows(ListingStyle style);

// Format a source listing, reading each line's address and object code through the line table of file in elf. Fails on
// mismatches between the line table and text.
std::expected<std::vector<std::string>, std::string> format_listing(const pepp::bts::AnyInputElf &elf,
                                                                    std::string_view file,
                                                                    const std::vector<std::string> &text,
                                                                    ListingStyle style);
// Format a source listing, using rows as the line table rather than reading it from the ELF.
std::expected<std::vector<std::string>, std::string>
format_listing(const pepp::bts::AnyInputElf &elf, bits::span<const pepp::bts::LineRange> rows,
               const std::vector<std::string> &text, ListingStyle style, const ListingRowFormatter &format_rows);

} // namespace pepp::tc
