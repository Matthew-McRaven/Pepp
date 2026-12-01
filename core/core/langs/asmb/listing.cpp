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

#include "core/langs/asmb/listing.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <map>
#include <optional>
#include "core/formats/elf/enums_sections.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::bts;

// Extract the bytes corresponding to a row. SHN_ABS rows are treated as absolute addresses, so the section is looked up
// by address. SHN_NOBITS sections have no bytes.
template <ElfBits B, ElfEndian E>
std::expected<bits::span<const u8>, std::string> row_bytes(const PackedElf<B, E> &elf, const LineRange &row) {
  if (row.end == row.start) return bits::span<const u8>{};
  const bool absolute = row.section == bits::to_underlying(SectionIndices::SHN_ABS);
  const u16 index = absolute ? section_at_address(elf, row.start) : row.section;
  if (index == 0 || index >= elf.section_headers.size())
    return std::unexpected(fmt::format("listing line {} at {:#x} is in no section", row.line, row.start));
  const auto &header = elf.section_headers[index];
  if (header.sh_type == bits::to_underlying(SectionTypes::SHT_NOBITS)) return bits::span<const u8>{};
  // Addresses in the line program are the section's address plus an offset, even in an ET_REL.
  const u64 address = header.sh_addr;
  std::optional<bits::span<const u8>> bytes;
  if (row.start >= address) bytes = section_bytes(elf, index, row.start - address, row.end - row.start);
  if (!bytes) return std::unexpected(fmt::format("listing line {} is outside its section", row.line));
  return *bytes;
}

template <ElfBits B, ElfEndian E>
std::expected<std::vector<std::string>, std::string>
format(const PackedElf<B, E> &elf, bits::span<const LineRange> rows, const std::vector<std::string> &text,
       pepp::tc::ListingStyle style, const pepp::tc::ListingRowFormatter &format_rows) {
  // LNP rows are 1-indexed.
  std::map<u32, const LineRange *> by_line;
  for (const auto &row : rows)
    if (!by_line.emplace(row.line, &row).second)
      return std::unexpected(fmt::format("listing line {} has more than one row", row.line));

  // Ensure that every line of the LNP is consumed, otherwise the listing text is inconsistent with the ELF.
  size_t used = 0;
  std::vector<std::string> ret;
  ret.reserve(text.size());
  const auto append = [&](std::vector<std::string> formatted) {
    for (auto &row : formatted) ret.emplace_back(std::move(row));
  };
  // LNP line numbers count continuation rows
  u32 number = 1;
  for (const auto &source : text) {
    const auto row = by_line.find(number);
    // A line not in the LNP has no address or object code.
    if (row == by_line.end()) {
      append(format_rows(std::nullopt, {}, source));
      ++number;
      continue;
    }
    ++used;
    const auto bytes = row_bytes(elf, *row->second);
    if (!bytes) return std::unexpected(bytes.error());
    // format_rows now responsible for formatting continuation lines too!
    append(format_rows(row->second->start, *bytes, source));
    number += std::max<u32>(1, static_cast<u32>((bytes->size() + style.bytes_per_row - 1) / style.bytes_per_row));
  }
  if (used != by_line.size())
    return std::unexpected(fmt::format("{} listing line rows do not start a listed line", by_line.size() - used));
  return ret;
}
} // namespace

pepp::tc::ListingRowFormatter pepp::tc::source_listing_rows(ListingStyle style) {
  return [style](std::optional<u64> start, bits::span<const u8> bytes, std::string_view source) {
    const int address_width = style.address_width, object_width = 2 * style.bytes_per_row;
    std::vector<char> hex(object_width);
    const auto hex_of = [&](bits::span<const u8> chunk) {
      return std::string(hex.data(), bits::bytesToAsciiHex(hex, chunk, {}));
    };
    std::vector<std::string> ret;
    if (!start) {
      ret.emplace_back(fmt::format("{:<{}} {:<{}} {}", "", address_width, "", object_width, source));
      return ret;
    }
    const auto first = bytes.first(std::min<size_t>(style.bytes_per_row, bytes.size()));
    const auto address = fmt::format("{:0{}X}", *start, address_width);
    ret.emplace_back(fmt::format("{:<{}} {:<{}} {}", address, address_width, hex_of(first), object_width, source));
    for (auto rest = bytes.subspan(first.size()); !rest.empty();) {
      const auto chunk = rest.first(std::min<size_t>(style.bytes_per_row, rest.size()));
      ret.emplace_back(fmt::format("{:<{}} {}", "", address_width, hex_of(chunk)));
      rest = rest.subspan(chunk.size());
    }
    return ret;
  };
}

std::expected<std::vector<std::string>, std::string> pepp::tc::format_listing(const pepp::bts::AnyInputElf &elf,
                                                                              std::string_view file,
                                                                              const std::vector<std::string> &text,
                                                                              ListingStyle style) {
  auto f = [&](const auto &input) -> std::expected<std::vector<std::string>, std::string> {
    if (const auto tables = pepp::tc::read_line_tables(*input); !tables) return std::unexpected(tables.error());
    else if (const auto table = tables->find(std::string(file)); table == tables->end())
      return std::unexpected(fmt::format("no line table for listing {}", file));
    else return format(*input, table->second.ranges(), text, style, source_listing_rows(style));
  };
  return std::visit(f, elf);
}

std::expected<std::vector<std::string>, std::string>
pepp::tc::format_listing(const pepp::bts::AnyInputElf &elf, bits::span<const pepp::bts::LineRange> rows,
                         const std::vector<std::string> &text, ListingStyle style,
                         const ListingRowFormatter &format_rows) {
  return std::visit([&](const auto &file) { return format(*file, rows, text, style, format_rows); }, elf);
}
