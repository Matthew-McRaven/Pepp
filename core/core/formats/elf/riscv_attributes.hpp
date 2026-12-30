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
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include "core/formats/elf/packed_ops.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace pepp::bts {

// A tag in .riscv.attributes, from the RISC-V ELF psABI.
enum class RISCVAttributeTag : u64 {
  // Precedes the attributes applying to a whole file.
  File = 1,
  StackAlign = 4,
  Arch = 5,
  UnalignedAccess = 6,
  PrivSpec = 8,
  PrivSpecMinor = 10,
  PrivSpecRevision = 12,
  AtomicABI = 14,
  X3RegUsage = 16,
};

// An odd tag takes a string, and an even one an integer.
using RISCVAttributeValue = std::variant<u64, std::string>;

// Appends the contents of a .riscv.attributes section. Omits 0, the default of every integer attribute.
void append_riscv_attributes(AStorage &out, const std::map<u64, RISCVAttributeValue> &attributes);
template <ElfBits B, ElfEndian E>
void add_riscv_attributes(PackedGrowableElfFile<B, E> &elf, const std::map<u64, RISCVAttributeValue> &attributes);
enum class RISCVAttributesError : u8 { UnknownVersion, Malformed };
std::string_view to_string(RISCVAttributesError error);
// Returns the attributes of the whole file by tag.
std::expected<std::map<u64, RISCVAttributeValue>, RISCVAttributesError>
read_riscv_attributes(bits::span<const u8> section);

template <ElfBits B, ElfEndian E>
void add_riscv_attributes(PackedGrowableElfFile<B, E> &elf, const std::map<u64, RISCVAttributeValue> &attributes) {
  const auto index = add_named_section(elf, ".riscv.attributes", SectionTypes::SHT_RISCV_ATTRIBUTES);
  append_riscv_attributes(*elf.section_data[index], attributes);
  elf.section_headers[index].sh_addralign = 1;
}

} // namespace pepp::bts
