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

#include "core/formats/dwarf/die_cu.hpp"
#include <array>
#include <catch.hpp>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

using namespace pepp::bts;

namespace {
std::vector<u8> bytes_of(const AStorage &s) {
  const auto bytes = s.get(0, s.size());
  return {bytes.begin(), bytes.end()};
}
} // namespace

TEST_CASE("DWARF abbreviations and compilation units", "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  using enum Tags;
  using enum AttributeNames;
  using enum AttributeForms;
  using enum ChildrenDetermination;
  // Values below 0x80 encode as a single ULEB128 byte of the same value.
  const auto byte = [](auto value) { return static_cast<u8>(bits::to_underlying(value)); };
  const std::vector<Abbreviation> abbreviations{
      {1, DW_TAG_compile_unit, DW_CHILDREN_yes,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_stmt_list, DW_FORM_sec_offset}, {DW_AT_low_pc, DW_FORM_addr}}},
      {2, DW_TAG_base_type, DW_CHILDREN_no, {{DW_AT_byte_size, DW_FORM_data1}}},
  };
  const auto code = [&](size_t index) { return static_cast<u8>(abbreviations[index].code); };
  BlockStorage abbrev, info;
  // An empty table first, so that the units' debug_abbrev_offset is nonzero.
  abbrev.append_uleb(0);
  const auto table = static_cast<u32>(write_abbreviations(abbrev, abbreviations));
  const auto abbrev_bytes = bytes_of(abbrev);
  // Per Section 7.5.3, each declaration is a code, tag, children flag, and (name, form) pairs ending in 0, 0. Code 0
  // ends the table.
  const std::vector<u8> expected_abbrev{
      0x00, // empty table
      code(0), byte(DW_TAG_compile_unit), byte(DW_CHILDREN_yes), byte(DW_AT_name), byte(DW_FORM_string),
      byte(DW_AT_stmt_list), byte(DW_FORM_sec_offset), byte(DW_AT_low_pc), byte(DW_FORM_addr), 0x00, 0x00,
      code(1), byte(DW_TAG_base_type), byte(DW_CHILDREN_no), byte(DW_AT_byte_size), byte(DW_FORM_data1), 0x00, 0x00,
      0x00, // end of table
  };
  CHECK(abbrev_bytes == expected_abbrev);
  CHECK(parse_abbreviations(abbrev_bytes, table) == abbreviations);
  ByteCursor cursor{abbrev_bytes};
  CHECK(parse_abbreviations(cursor) == std::vector<Abbreviation>{});
  CHECK(parse_abbreviations(cursor) == abbreviations);
  CHECK(cursor.remaining() == 0);
  // Per Section 7.5.2, code 0 is reserved for null entries.
  CHECK_THROWS_AS(write_abbreviations(abbrev, std::array<Abbreviation, 1>{{{0, DW_TAG_base_type, DW_CHILDREN_no}}}),
                  std::logic_error);

  const auto write_unit = [&](std::string_view name, u64 stmt_list) {
    CompileUnitWriter<ElfEndian::be> unit(info, abbreviations[0], 2, table);
    unit.value({.string = name});
    unit.value({.number = stmt_list});
    unit.value({.number = 0x0100});
    unit.child(abbreviations[1]).value({.number = 1});
    return unit.offset();
  };
  CHECK(write_unit("a.pep", 0x10) == 0);
  const std::vector<u8> expected{
      // Section 7.5.1.1 items 1-5: unit_length (24), version, unit_type, address_size, debug_abbrev_offset.
      0x00, 0x00, 0x00, 0x18, 0x00, 0x05, byte(UnitTypes::DW_UT_compile), 0x02, 0x00, 0x00, 0x00, 0x01,
      code(0), 'a', '.', 'p', 'e', 'p', 0x00, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, // compilation unit
      code(1), 0x01,                                                                   // base type
      0x00,                                                                            // null entry
  };
  CHECK(bytes_of(info) == expected);
  // A second unit, so that the reader must advance past the first.
  CHECK(write_unit("b.pepl", 0x20) == expected.size());

  const auto info_bytes = bytes_of(info);
  const CompileUnitReader<ElfEndian::be> reader(info_bytes, abbrev_bytes);
  std::vector<std::pair<std::string_view, u64>> units;
  for (const auto &unit : reader) {
    REQUIRE(unit.has_value());
    CHECK(unit->tag == DW_TAG_compile_unit);
    CHECK(unit->find(DW_AT_low_pc)->number == 0x0100);
    units.emplace_back(unit->find(DW_AT_name)->string, unit->find(DW_AT_stmt_list)->number);
  }
  CHECK(units == std::vector<std::pair<std::string_view, u64>>{{"a.pep", 0x10}, {"b.pepl", 0x20}});
  // The second unit's entries start after its header.
  const auto second = reader.unit(expected.size()).value();
  CHECK(second.root().value().offset == expected.size() + sizeof(PackedCompileUnitHeader<ElfEndian::be>));

  // Returns true if the first unit is an error and iteration stops after it.
  const auto first_fails = [](bits::span<const u8> section, bits::span<const u8> table) {
    const CompileUnitReader<ElfEndian::be> bad(section, table);
    auto it = bad.begin();
    return it != bad.end() && !it->has_value() && ++it == bad.end();
  };
  CHECK(first_fails(info_bytes, {}));
  // Set the first unit_length's low byte too short for the 12-byte header, then past the end of .debug_info.
  for (const u8 length : {u8{4}, u8{0xF0}}) {
    auto truncated = info_bytes;
    truncated[3] = length;
    CHECK(first_fails(truncated, abbrev_bytes));
  }
}
