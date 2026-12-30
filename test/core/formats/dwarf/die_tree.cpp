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

#include "core/formats/dwarf/die_tree.hpp"
#include <catch.hpp>
#include <stdexcept>
#include <vector>

using namespace pepp::bts;

TEST_CASE("DWARF compilation units written from a tree",
          "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  using enum Tags;
  using enum AttributeNames;
  using enum AttributeForms;
  constexpr auto E = ElfEndian::be;
  constexpr u8 address_size = 2;
  // struct T { struct T *a, *b; } head; int f(int n);
  DebugInfoTree tree;
  tree.append_attribute(tree.root(), DW_AT_name, DW_FORM_string, "a.c");
  const auto head = tree.append_child(tree.root(), DW_TAG_variable);
  const auto record = tree.append_child(tree.root(), DW_TAG_structure_type);
  const auto pointer = tree.append_child(tree.root(), DW_TAG_pointer_type);
  const auto function = tree.append_child(tree.root(), DW_TAG_subprogram);
  const auto a = tree.append_child(record, DW_TAG_member), b = tree.append_child(record, DW_TAG_member);
  tree.append_attribute(head, DW_AT_type, DW_FORM_ref4, record);
  tree.append_attribute(head, DW_AT_location, DW_FORM_exprloc, SectionedAddress{"head", 0x0102});
  for (const auto member : {a, b}) tree.append_attribute(member, DW_AT_type, DW_FORM_ref4, pointer);
  tree.append_attribute(pointer, DW_AT_type, DW_FORM_ref4, record);
  tree.append_attribute(function, DW_AT_low_pc, DW_FORM_addr, SectionedAddress{"f"});
  tree.append_attribute(function, DW_AT_frame_base, DW_FORM_exprloc, FrameBase{"f"});
  const auto parameter = tree.append_child(function, DW_TAG_formal_parameter);
  tree.append_attribute(parameter, DW_AT_location, DW_FORM_exprloc, FrameObject{"f", 1, -4});
  const auto aligned = tree.append_child(function, DW_TAG_variable);
  tree.append_attribute(aligned, DW_AT_location, DW_FORM_exprloc,
                        FrameObject{.function = "f", .index = 2, .offset = -20, .alignment = 16});
  tree.append_attribute(tree.root(), DW_AT_stmt_list, DW_FORM_sec_offset, SectionOffset{".debug_line", 6});
  CHECK_THROWS_AS(tree.append_attribute(head, DW_AT_name, DW_FORM_ref4, "head"), std::logic_error);

  const AbbreviationSet abbreviations(tree);
  // Members a and b share an abbreviation.
  CHECK(abbreviations.abbreviations().size() == 8);
  CHECK(&abbreviations[a] == &abbreviations[b]);

  BlockStorage abbrev, info;
  const auto table = static_cast<u32>(write_abbreviations(abbrev, abbreviations.abbreviations()));
  // Write two units, so that the checked one starts at a nonzero offset.
  write_compile_unit<E>(info, tree, abbreviations, address_size, table);
  const auto unit_offset = info.size();
  const auto fields = write_compile_unit<E>(info, tree, abbreviations, address_size, table);
  CHECK(fields.abbrev_offset_field == unit_offset + offsetof(PackedCompileUnitHeader<E>, debug_abbrev_offset));

  const auto section = [](const BlockStorage &storage) { return storage.get(0, storage.size()); };
  const CompileUnitReader<E> reader(section(info), section(abbrev));
  std::vector<DebugInfoEntry> entries;
  for (const auto &entry : reader.unit(unit_offset).value()) entries.push_back(entry.value());
  // Prefix order is the unit, head, the record, its two members, the pointer, the function, its parameter and a local.
  REQUIRE(entries.size() == 9);
  CHECK(entries[4].depth == 2);
  const auto type_of = [&](const DebugInfoEntry &entry) { return unit_offset + entry.find(DW_AT_type)->number; };
  CHECK(type_of(entries[1]) == entries[2].offset);
  CHECK(type_of(entries[3]) == entries[5].offset);
  CHECK(type_of(entries[5]) == entries[2].offset);

  const auto expression = [](const DebugInfoEntry &entry, AttributeNames name) {
    const auto block = entry.find(name)->block;
    return std::vector<u8>(block.begin(), block.end());
  };
  using enum Operations;
  CHECK(expression(entries[6], DW_AT_frame_base) == std::vector<u8>{std::to_underlying(DW_OP_call_frame_cfa)});
  CHECK(expression(entries[7], DW_AT_location) == std::vector<u8>{std::to_underlying(DW_OP_fbreg), 0x7C});
  // DW_OP_fbreg adds 15 to the offset, and DW_OP_and clears the low 4 bits.
  CHECK(expression(entries[8], DW_AT_location) == std::vector<u8>{std::to_underlying(DW_OP_fbreg), 0x7B,
                                                                  std::to_underlying(DW_OP_consts), 0x70,
                                                                  std::to_underlying(DW_OP_and)});

  REQUIRE(fields.addresses.size() == 2);
  CHECK(fields.addresses[0].second.symbol == "head");
  // The expression's length and DW_OP_addr precede the address.
  CHECK(fields.addresses[0].first == entries[1].attributes[1].offset + 2);
  CHECK(info.get(fields.addresses[0].first, 2)[1] == 0x02);
  CHECK(fields.addresses[1].second.symbol == "f");
  CHECK(fields.addresses[1].first == entries[6].attributes[0].offset);
  REQUIRE(fields.section_offsets.size() == 1);
  CHECK(fields.section_offsets[0].second.section == ".debug_line");
  CHECK(fields.section_offsets[0].first == entries[0].attributes[1].offset);
  CHECK(entries[0].attributes[1].value.number == 6);

  tree.append_attribute(function, DW_AT_high_pc, DW_FORM_data4, SymbolSize{"f"});
  const AbbreviationSet unresolved(tree);
  CHECK_THROWS_AS(write_compile_unit<E>(info, tree, unresolved, address_size, table), std::logic_error);
}
