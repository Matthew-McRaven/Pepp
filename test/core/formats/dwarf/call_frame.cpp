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

#include "core/formats/dwarf/call_frame.hpp"
#include <catch.hpp>
#include <cstddef>
#include <string>
#include <vector>

using namespace pepp::bts;
using enum CallFrameOpcodes;

namespace {
// The CIE of DWARF 5 Table D.5.
const CommonInformationEntry example_cie{
    .address_size = 4, .code_alignment_factor = 4, .data_alignment_factor = -4, .return_address_register = 8};
const CallFrameInstruction example_initial_instructions[] = {
    {DW_CFA_def_cfa, {7, 0}}, {DW_CFA_same_value, {0}}, {DW_CFA_undefined, {1}},  {DW_CFA_undefined, {2}},
    {DW_CFA_undefined, {3}},  {DW_CFA_same_value, {4}}, {DW_CFA_same_value, {5}}, {DW_CFA_same_value, {6}},
    {DW_CFA_same_value, {7}}, {DW_CFA_register, {8, 1}}};

// clang-format off
// Tables D.5 and D.6 in big-endian order.
const std::vector<u8> example_bytes{
    // length (36), CIE_id, version, augmentation, address_size, segment_selector_size
    0x00, 0x00, 0x00, 0x24, 0xff, 0xff, 0xff, 0xff, 0x04, 0x00, 0x04, 0x00,
    // code_alignment_factor, data_alignment_factor, return_address_register
    0x04, 0x7c, 0x08,
    0x0c, 0x07, 0x00, 0x08, 0x00, 0x07, 0x01, 0x07, 0x02, 0x07, 0x03,
    0x08, 0x04, 0x08, 0x05, 0x08, 0x06, 0x08, 0x07, 0x09, 0x08, 0x01, 0x00, 0x00, 0x00,
    // length (40), CIE_pointer, initial_location, address_range
    0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x54,
    0x41, 0x0e, 0x0c, 0x41, 0x88, 0x01, 0x41, 0x86, 0x02, 0x41, 0x0d, 0x06, 0x41, 0x84, 0x03,
    0x4c, 0xc4, 0x41, 0xc6, 0x0d, 0x07, 0x41, 0xc8, 0x41, 0x0e, 0x00, 0x00, 0x00,
};
// clang-format on
} // namespace

TEST_CASE("Writing call frame information", "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  BlockStorage out;
  SECTION("The example in Appendix D.6") {
    {
      CallFrameEntryWriter<ElfEndian::be> cie(out, example_cie);
      for (const auto &instruction : example_initial_instructions) cie.append(instruction);
      CHECK(cie.offset() == 0);
    }
    {
      CallFrameEntryWriter<ElfEndian::be> fde(out, example_cie, {.initial_location = 0x1000, .address_range = 84});
      CHECK(fde.cie_pointer_field() == 44);
      CHECK(fde.initial_location_field() == 48);
      const auto append_row = [&](u64 delta, const CallFrameInstruction &instruction) {
        fde.append_advance_loc(delta);
        fde.append(instruction);
      };
      append_row(4, {DW_CFA_def_cfa_offset, {12}});
      append_row(4, {DW_CFA_offset, {8, 1}});
      append_row(4, {DW_CFA_offset, {6, 2}});
      append_row(4, {DW_CFA_def_cfa_register, {6}});
      append_row(4, {DW_CFA_offset, {4, 3}});
      append_row(48, {DW_CFA_restore, {4}});
      append_row(4, {DW_CFA_restore, {6}});
      fde.append({DW_CFA_def_cfa_register, {7}});
      append_row(4, {DW_CFA_restore, {8}});
      append_row(4, {DW_CFA_def_cfa_offset, {0}});
    }
    CHECK_THAT(out.get(0, out.size()), Catch::Matchers::RangeEquals(example_bytes));
  }
  SECTION("The shortest advance of the location") {
    CallFrameEntryWriter<ElfEndian::be> cie(out, {.address_size = 1});
    const auto instructions = out.size();
    for (const u64 delta : {0x3f, 0x40, 0x100, 0x10000}) cie.append_advance_loc(delta);
    const std::vector<u8> expected{0x7f, 0x02, 0x40, 0x03, 0x01, 0x00, 0x04, 0x00, 0x01, 0x00, 0x00};
    CHECK_THAT(out.get(instructions, out.size() - instructions), Catch::Matchers::RangeEquals(expected));
  }
  SECTION("Broken invariants") {
    CallFrameEntryWriter<ElfEndian::be> cie(out, example_cie);
    CHECK_THROWS_AS(cie.append_advance_loc(2), std::logic_error);
    CHECK_THROWS_AS(cie.append({DW_CFA_offset, {64, 1}}), std::logic_error);
    CHECK_THROWS_AS(cie.append({DW_CFA_lo_user}), std::logic_error);
  }
}

TEST_CASE("Reading call frame information", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  auto bytes = example_bytes;
  const auto first_error = [&] {
    for (const auto &entry : CallFrameReader<ElfEndian::be>(bytes))
      if (!entry) return entry.error();
    return std::string();
  };
  SECTION("The example in Appendix D.6") {
    const CallFrameReader<ElfEndian::be> entries(bytes);
    auto it = entries.begin();
    REQUIRE(it != entries.end());
    REQUIRE(*it);
    const auto cie = (*it)->cie;
    CHECK((*it)->length == 36);
    CHECK_FALSE((*it)->fde);
    CHECK(cie.address_size == 4);
    CHECK(cie.code_alignment_factor == 4);
    CHECK(cie.data_alignment_factor == -4);
    CHECK(cie.return_address_register == 8);
    REQUIRE(++it != entries.end());
    REQUIRE(*it);
    CHECK((*it)->offset == 40);
    REQUIRE((*it)->fde);
    const auto fde = *(*it)->fde;
    CHECK(fde.cie_pointer == 0);
    CHECK(fde.initial_location == 0x1000);
    CHECK(fde.address_range == 84);
    CHECK(++it == entries.end());

    for (const auto &instructions : {cie.initial_instructions, fde.instructions}) {
      BlockStorage out;
      for (const auto &instruction : CallFrameInstructionReader<ElfEndian::be>(instructions, cie.address_size)) {
        REQUIRE(instruction);
        write_call_frame_instruction<ElfEndian::be>(out, *instruction, cie.address_size);
      }
      CHECK_THAT(out.get(0, out.size()), Catch::Matchers::RangeEquals(instructions));
    }

    u64 location = fde.initial_location;
    for (const auto &instruction : CallFrameInstructionReader<ElfEndian::be>(fde.instructions, cie.address_size))
      location = next_location(*instruction, cie, location);
    CHECK(location == 0x1000 + 80);
  }
  SECTION("Unsupported CIEs") {
    const auto [offset, value, error] = GENERATE(table<size_t, u8, std::string>({
        {offsetof(PackedCommonInformationEntry<ElfEndian::be>, version), 1, "unsupported CIE version 1"},
        {offsetof(PackedCommonInformationEntry<ElfEndian::be>, augmentation), 'z', "unsupported CIE augmentation"},
        {offsetof(PackedCommonInformationEntry<ElfEndian::be>, segment_selector_size), 2,
         "segment selectors are not supported"},
    }));
    bytes[offset] = value;
    CHECK(first_error() == error);
  }
  SECTION("An FDE pointing to no CIE") {
    constexpr size_t fde = 40;
    // The field's low byte.
    u8 &cie_pointer = bytes[fde + offsetof(PackedFrameDescriptionEntry<ElfEndian::be>, CIE_pointer) + 3];
    cie_pointer = 40;
    CHECK(first_error() == "CIE_pointer does not point to a CIE");
    cie_pointer = 0xff;
    CHECK(first_error() == "CIE_pointer is past the end of .debug_frame");
  }
  SECTION("An unknown instruction") {
    const CallFrameInstructionReader<ElfEndian::be> instructions({bytes.data(), 1}, 4);
    bytes[0] = bits::to_underlying(DW_CFA_hi_user);
    REQUIRE_FALSE(*instructions.begin());
    CHECK(instructions.begin()->error() == "unsupported call frame instruction");
  }
}
