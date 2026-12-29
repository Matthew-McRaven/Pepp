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
#include <functional>
#include <optional>
#include "core/formats/elf/enums_sections.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::bts;

// Extract the bytes corresponding to a row. SHN_ABS rows are treated as absolute addresses, so the section is looked up
// by address. SHN_NOBITS sections have no bytes.
template <ElfBits B, ElfEndian E>
std::expected<bits::span<const u8>, std::string> row_bytes(const PackedElf<B, E> &elf, const LineRow &row) {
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

// Place the address and object code columns before the text, and continue object code onto further rows.
std::vector<std::string> source_rows(pepp::tc::asmb::ListingStyle style, std::optional<u64> start,
                                     bits::span<const u8> bytes, std::string_view source) {
  const int address_width = style.address_width, object_width = 2 * style.bytes_per_row;
  const std::string gap(style.address_gap, ' ');
  std::vector<char> hex(object_width);
  const auto hex_of = [&](bits::span<const u8> chunk) {
    return std::string(hex.data(), bits::bytes_to_ascii_hex(hex, chunk, {}));
  };
  std::vector<std::string> ret;
  if (!start) {
    ret.emplace_back(fmt::format("{:<{}}{}{:<{}} {}", "", address_width, gap, "", object_width, source));
    return ret;
  }
  const auto first = bytes.first(std::min<size_t>(style.bytes_per_row, bytes.size()));
  const auto address = fmt::format("{:0{}X}", *start, address_width);
  ret.emplace_back(fmt::format("{:<{}}{}{:<{}} {}", address, address_width, gap, hex_of(first), object_width, source));
  for (auto rest = bytes.subspan(first.size()); !rest.empty();) {
    const auto chunk = rest.first(std::min<size_t>(style.bytes_per_row, rest.size()));
    ret.emplace_back(fmt::format("{:<{}}{}{}", "", address_width, gap, hex_of(chunk)));
    rest = rest.subspan(chunk.size());
  }
  return ret;
}

std::string rstrip(std::string row) {
  while (!row.empty() && row.back() == ' ') row.pop_back();
  return row;
}

// Only the first row is right-stripped. Continuation rows keep their padding, as in the book's exported figures.
std::vector<std::string> object_rows(pepp::tc::asmb::ListingStyle style, std::optional<u64> address,
                                     bits::span<const u8> bytes, std::string_view suffix, size_t width,
                                     const std::function<std::string(bits::span<const u8>)> &chunk) {
  const auto first = bytes.first(std::min<size_t>(style.bytes_per_row, bytes.size()));
  const auto prefix = address ? fmt::format("{:0{}X}", *address, style.address_width) : std::string();
  std::vector<std::string> ret{
      rstrip(fmt::format("{:>{}}     {:<{}}{}", prefix, style.address_width, chunk(first), width, suffix))};
  for (auto rest = bytes.subspan(first.size()); !rest.empty();) {
    const auto next = rest.first(std::min<size_t>(style.bytes_per_row, rest.size()));
    ret.emplace_back(fmt::format("{:>{}}     {:<{}}", "", style.address_width, chunk(next), width));
    rest = rest.subspan(next.size());
  }
  return ret;
}

// Format one source line as rows of a hex listing (e.g., `0000     D1000F ;Load byte`), as in CS6E chapter 4.
// Comments are included on the first line only.
std::vector<std::string> hex_rows(pepp::tc::asmb::ListingStyle style, std::optional<u64> address,
                                  bits::span<const u8> bytes, std::string_view comment) {
  const auto hex = [](bits::span<const u8> chunk) {
    std::string ret(2 * chunk.size(), '\0');
    bits::bytes_to_ascii_hex(bits::span<char>(ret.data(), ret.size()), chunk, {});
    return ret;
  };
  const auto suffix = comment.empty() ? std::string(" ") : fmt::format(" ;{}", comment);
  return object_rows(style, address, bytes, suffix, 2 * style.bytes_per_row, hex);
}

// As hex_rows, but in binary nybbles (e.g., `0000     1101 0001 1111 1111`) and without the comment.
std::vector<std::string> bin_rows(pepp::tc::asmb::ListingStyle style, std::optional<u64> address,
                                  bits::span<const u8> bytes) {
  const auto bin = [](bits::span<const u8> chunk) {
    std::string ret;
    for (const u8 byte : chunk) ret += fmt::format("{:04b} {:04b} ", byte >> 4, byte & 0xF);
    return ret;
  };
  return object_rows(style, address, bytes, "", 9 * style.bytes_per_row - 1, bin);
}

template <ElfBits B, ElfEndian E>
std::expected<std::vector<std::string>, std::string> format(const PackedElf<B, E> &elf, bits::span<const LineRow> rows,
                                                            const pepp::tc::asmb::Listing &listing) {
  const auto &text = listing.text;
  const auto &style = listing.style;
  const auto print_rows = [&](std::optional<u64> address, bits::span<const u8> bytes, std::string_view line) {
    switch (listing.kind) {
    case pepp::tc::asmb::ListingKind::Hex: return hex_rows(style, address, bytes, line);
    case pepp::tc::asmb::ListingKind::Binary: return bin_rows(style, address, bytes);
    default: return source_rows(style, address, bytes, line);
    }
  };
  std::vector<std::string> ret;
  ret.reserve(text.size());
  const auto append = [&](std::vector<std::string> formatted) {
    for (auto &row : formatted) ret.emplace_back(std::move(row));
  };
  auto row = rows.begin();
  for (const auto &source : text) {
    // Line numbers count printed rows, including object-code continuations.
    if (row == rows.end() || row->line != ret.size() + 1) {
      append(print_rows(std::nullopt, {}, source));
      continue;
    }
    const auto bytes = row_bytes(elf, *row);
    if (!bytes) return std::unexpected(bytes.error());
    append(print_rows(row->start, *bytes, source));
    ++row;
  }
  // Leftover rows indicate broken line tables.
  if (row != rows.end()) return std::unexpected(fmt::format("listing line {} does not start a listed line", row->line));
  return ret;
}
} // namespace

std::expected<std::vector<std::string>, std::string> pepp::tc::asmb::format_listing(const pepp::bts::AnyInputElf &elf,
                                                                                    const Listing &listing) {
  return format_listing(elf, listing.rows, listing);
}

std::expected<std::vector<std::string>, std::string>
pepp::tc::asmb::format_listing(const pepp::bts::AnyInputElf &elf, bits::span<const pepp::bts::LineRow> rows,
                               const Listing &listing) {
  return std::visit([&](const auto &file) { return format(*file, rows, listing); }, elf);
}
