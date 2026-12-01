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
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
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
  Hex,
  Binary,
};

struct ListingStyle {
  u8 address_width;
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
  std::vector<pepp::bts::LineRange> rows;
};

// Formats one line's source column.
using ListingFormatter = std::function<std::string(const LinearIR &)>;

// Lay out a listing of source_order
template <typename Address>
Listing layout_listing(ListingKind kind, ListingStyle style, std::string file, const IRProgram &source_order,
                       const std::vector<std::pair<SectionDescriptor, IRProgram>> &sections,
                       const IRMemoryAddressTable<Address> &addresses, const ListingFormatter &format) {
  const bool source = kind == ListingKind::Assembler;
  Listing ret{.kind = kind, .style = style, .file = std::move(file), .text = {}, .rows = {}};
  // Determine all IR:section mappings up front to avoid repeated probes over section.
  std::unordered_map<const LinearIR *, u16> section_of;
  for (const auto &[desc, lines] : sections)
    for (const auto &line : lines) section_of.emplace(line.get(), desc.section_index);

  u32 row = 1; // 0 is invalid, so start at 1.
  for (const auto &line : source_order) {
    if (hidden_from_listing(*line)) continue;
    if (!source && line->type() == CommentLine::TYPE) continue;
    const auto *comment = line->template typed_attribute<Comment>();
    ret.text.emplace_back(source ? format(*line) : comment ? comment->value : std::string());
    const auto it = addresses.find(line.get());
    const u64 size = it == addresses.cend() || object_code_suppressed(*line) ? 0 : it->second.size;
    // A symbol-only line lists the symbol's value as its address.
    const auto *symbol = dynamic_cast<const SymbolLine *>(line.get());
    std::optional<u64> start;
    if (symbol && symbol->symbol.entry->value) start = symbol->symbol.entry->value->value().bitPattern;
    else if (it != addresses.cend()) start = it->second.address;
    if (const auto section = section_of.find(line.get()); start && section != section_of.end())
      ret.rows.push_back({.line = row, .section = section->second, .start = *start, .end = *start + size});
    // The first row always prints, even without object code. Each further row continues the object code.
    row += std::max<u64>(1, (size + style.bytes_per_row - 1) / style.bytes_per_row);
  }
  return ret;
}

// Format a listing, reading each line's object code from elf. Fails on mismatches between the line table and text.
std::expected<std::vector<std::string>, std::string> format_listing(const pepp::bts::AnyInputElf &elf,
                                                                    const Listing &listing);
// Format a listing, using rows as the line table rather than reading it from the ELF.
std::expected<std::vector<std::string>, std::string>
format_listing(const pepp::bts::AnyInputElf &elf, bits::span<const pepp::bts::LineRange> rows, const Listing &listing);

} // namespace pepp::tc
