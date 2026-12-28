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

#include "core/formats/dwarf/die.hpp"
#include <algorithm>
#include <catch.hpp>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/elf/packed_storage.hpp"

using namespace pepp::bts;

namespace {
std::vector<u8> bytes_of(const AStorage &s) {
  const auto bytes = s.get(0, s.size());
  return {bytes.begin(), bytes.end()};
}
} // namespace

TEST_CASE("DWARF debugging information entry trees", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  using enum Tags;
  using enum AttributeNames;
  using enum AttributeForms;
  using enum ChildrenDetermination;
  constexpr auto E = ElfEndian::le;
  constexpr u8 address_size = 2;
  const std::vector<Abbreviation> abbreviations{
      {1, DW_TAG_compile_unit, DW_CHILDREN_yes, {{DW_AT_name, DW_FORM_string}}},
      {2, DW_TAG_label, DW_CHILDREN_no, {{DW_AT_name, DW_FORM_string}, {DW_AT_low_pc, DW_FORM_addr}}},
      {3, DW_TAG_lexical_block, DW_CHILDREN_yes, {{DW_AT_low_pc, DW_FORM_addr}, {DW_AT_high_pc, DW_FORM_data2}}},
      {4, DW_TAG_variable, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_location, DW_FORM_exprloc}, {DW_AT_external, DW_FORM_flag}}},
      {5, DW_TAG_constant, DW_CHILDREN_no, {{DW_AT_name, DW_FORM_string}, {DW_AT_const_value, DW_FORM_sdata}}},
  };
  // DW_OP_addr (0x03, Table 7.9) followed by a 2-byte address.
  const std::vector<u8> location{0x03, 0x20, 0x00};

  BlockStorage info;
  size_t operand = 0;
  {
    DebugInfoEntryWriter<E> root(info, abbreviations[0], address_size);
    root.value({.string = "b.pep"});
    auto label = root.child(abbreviations[1]);
    label.value({.string = "start"});
    label.value({.number = 0x10});
    {
      auto block = root.child(abbreviations[2]);
      block.value({.number = 0x10});
      block.value({.number = 4});
      auto variable = block.child(abbreviations[3]);
      variable.value({.string = "x"});
      operand = variable.address_location(0x20);
      variable.value({.number = 1});
    }
    auto constant = root.child(abbreviations[4]);
    constant.value({.string = "K"});
    constant.value({.number = static_cast<u64>(-1)});
  }
  const auto info_bytes = bytes_of(info);

  // Nonzero, so that each entry's offset must count from the start of .debug_info.
  constexpr size_t entries_offset = 0x40;
  const auto reader_of = [&](bits::span<const u8> bytes) {
    return DebugInfoEntryReader<E>(entries_offset, bytes, abbreviations, address_size);
  };
  const auto reader = reader_of(info_bytes);
  std::vector<std::pair<Tags, u32>> shape;
  for (const auto &entry : reader) shape.emplace_back(entry.value().tag, entry.value().depth);
  CHECK(shape == std::vector<std::pair<Tags, u32>>{{DW_TAG_compile_unit, 0},
                                                   {DW_TAG_label, 1},
                                                   {DW_TAG_lexical_block, 1},
                                                   {DW_TAG_variable, 2},
                                                   {DW_TAG_constant, 1}});
  const auto root = reader.begin();
  CHECK(root->value().offset == entries_offset);
  CHECK(reader.root().value().offset == entries_offset);
  // The iterator owns the entry, so it must outlive the reference.
  const auto variable_it = std::ranges::next(root, 3);
  const auto &variable = variable_it->value();
  CHECK(std::ranges::equal(variable.find(DW_AT_location)->block, location));
  CHECK(info_bytes[operand] == location[1]);
  CHECK(variable.abbreviation_code == abbreviations[3].code);
  // The expression's length and DW_OP_addr precede the operand.
  CHECK(variable.attributes[1].offset == entries_offset + operand - 2);
  CHECK(variable.find(DW_AT_external)->number == 1);
  CHECK(variable.find(DW_AT_low_pc) == nullptr);
  const auto constant = std::ranges::next(root, 4);
  CHECK(static_cast<i64>(constant->value().find(DW_AT_const_value)->number) == -1);

  // Returns the first error from decoding bytes, or an empty string.
  const auto first_error = [&](bits::span<const u8> bytes) -> std::string {
    for (const auto &entry : reader_of(bytes))
      if (!entry) return entry.error();
    return "";
  };
  // A childless label as the root.
  const std::vector<u8> label{static_cast<u8>(abbreviations[1].code), 'a', 0x00, 0x10, 0x00};
  const auto after_label = [&](std::vector<u8> more) {
    more.insert(more.begin(), label.begin(), label.end());
    return first_error(more);
  };
  CHECK(after_label({0x00}) == "null entry outside of any children");
  CHECK(after_label(label) == "unit has more than one root entry");
  auto unknown = info_bytes;
  unknown[constant->value().offset - entries_offset] = 9;
  CHECK(first_error(unknown) == "no abbreviation declares the entry's code");
  // Drop the null entry closing the root's children.
  auto truncated = info_bytes;
  truncated.pop_back();
  CHECK(first_error(truncated) == "unit ends before the null entry closing its children");
}
