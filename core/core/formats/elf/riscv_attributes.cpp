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
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/formats/byte_cursor.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::bts {
namespace {
constexpr u8 format_version = 'A';
constexpr std::string_view vendor = "riscv";
constexpr auto file_tag = bits::to_underlying(RISCVAttributeTag::File);

void append_attribute(AStorage &out, u64 tag, const RISCVAttributeValue &value) {
  if (const auto *number = std::get_if<u64>(&value)) {
    if (*number == 0) return;
    out.append_uleb(tag);
    out.append_uleb(*number);
  } else {
    out.append_uleb(tag);
    out.append_cstr(std::get<std::string>(value));
  }
}

// Consumes a block and returns a reader over it. Its length counts from an offset at or before the cursor.
ByteCursor read_block(ByteCursor &cursor, size_t start) {
  const u32 length = cursor.fixed<U32<ElfEndian::le>>();
  const size_t header = cursor.offset - start;
  if (length < header) cursor.fail("the length of a subsection is too small");
  return ByteCursor(cursor.bytes(cursor.ok() ? length - header : 0));
}

RISCVAttributeValue read_value(ByteCursor &cursor, u64 tag) {
  if (tag % 2 == 0) return cursor.uleb();
  return std::string(cursor.cstr());
}
} // namespace

void append_riscv_attributes(AStorage &out, const std::map<u64, RISCVAttributeValue> &attributes) {
  BlockStorage body;
  for (const auto &[tag, value] : attributes) append_attribute(body, tag, value);
  // Each length counts itself. The inner length also counts the preceding tag.
  const u32 file_length = static_cast<u32>(1 + sizeof(u32) + body.size());
  const u32 vendor_length = static_cast<u32>(sizeof(u32) + vendor.size() + 1 + file_length);
  out.append(format_version);
  out.append(U32<ElfEndian::le>(vendor_length));
  out.append_cstr(vendor);
  out.append_uleb(file_tag);
  out.append(U32<ElfEndian::le>(file_length));
  out.append(body.get(0, body.size()));
}

std::string_view to_string(RISCVAttributesError error) {
  switch (error) {
  case RISCVAttributesError::UnknownVersion: return "unknown attributes version";
  case RISCVAttributesError::Malformed: return "malformed section";
  }
  return "unknown error";
}

std::expected<std::map<u64, RISCVAttributeValue>, RISCVAttributesError>
read_riscv_attributes(bits::span<const u8> section) {
  std::map<u64, RISCVAttributeValue> ret;
  ByteCursor cursor(section);
  if (cursor.fixed<u8>() != format_version) return std::unexpected(RISCVAttributesError::UnknownVersion);
  while (cursor.ok() && cursor.remaining() > 0) {
    ByteCursor subsection = read_block(cursor, cursor.offset);
    if (subsection.cstr() != vendor) continue;
    while (subsection.ok() && subsection.remaining() > 0) {
      const size_t start = subsection.offset;
      const u64 scope = subsection.uleb();
      ByteCursor attributes = read_block(subsection, start);
      if (scope != file_tag) continue;
      while (attributes.ok() && attributes.remaining() > 0) {
        const u64 tag = attributes.uleb();
        ret.insert_or_assign(tag, read_value(attributes, tag));
      }
      if (!attributes.ok()) return std::unexpected(RISCVAttributesError::Malformed);
    }
    if (!subsection.ok()) return std::unexpected(RISCVAttributesError::Malformed);
  }
  if (!cursor.ok()) return std::unexpected(RISCVAttributesError::Malformed);
  return ret;
}

} // namespace pepp::bts
