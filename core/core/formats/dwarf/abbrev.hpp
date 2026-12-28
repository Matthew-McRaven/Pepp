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
#include <cstddef>
#include <expected>
#include <string>
#include <vector>
#include "../../integers.h"
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

// One attribute specification of an abbreviation, per Section 7.5.4.
// Serialized as a LEB128 pair, so this struct does not appear in the specification.
struct AttributeSpecification {
  AttributeNames name;
  AttributeForms form;
  bool operator==(const AttributeSpecification &) const = default;
};

// One abbreviation declaration, per Section 7.5.3.
// Serialized as a LEB128 pair, so this struct does not appear in the specification.
struct Abbreviation {
  u64 code;
  Tags tag;
  ChildrenDetermination children;
  std::vector<AttributeSpecification> attributes;
  bool operator==(const Abbreviation &) const = default;
};

// Appends an abbreviations table, ending in a 0 code, and returns its offset in `out`.
// DW_FORM_implicit_const is not supported, since its specification carries a third part.
// Per: Section 7.5.3 and 4.
size_t write_abbreviations(AStorage &out, bits::span<const Abbreviation> abbreviations);
// Decode the abbreviations table at offset in .debug_abbrev. Like write_abbreviations, rejects DW_FORM_implicit_const.
std::expected<std::vector<Abbreviation>, std::string> parse_abbreviations(bits::span<const u8> abbrev, size_t offset);
// Decode one abbreviations table, and leave the cursor after its 0 code.
std::expected<std::vector<Abbreviation>, std::string> parse_abbreviations(ByteCursor &c);

} // namespace pepp::bts
