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

#include "core/formats/elf/packed_io.hpp"
#include <catch.hpp>
#include <fstream>
#include <iterator>
#include "core/formats/elf/packed_input_group.hpp"
#include "core/formats/elf/packed_ops.hpp"

namespace {
using namespace pepp::bts;

std::vector<u8> bytes_of(const std::shared_ptr<const AStorage> &data) {
  const auto span = data->get(0, data->size());
  return {span.begin(), span.end()};
}

std::vector<u8> file_bytes(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
} // namespace

TEST_CASE("Serialize a growable ELF", "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  const std::vector<u8> contents{0x01, 0x02, 0x03};
  PackedGrowableElfLE32 elf(ElfFileType::ET_EXEC, ElfMachineType::EM_PEP10, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  const auto text = add_named_section(elf, ".text", SectionTypes::SHT_PROGBITS);
  elf.section_data[text]->append(bits::span<const u8>{contents});
  elf.add_segment(SegmentType::PT_LOAD, SegmentFlags::PF_R);
  const std::vector<SegmentLayoutConstraint> constraints{
      {.alignment = 1, .from_sec = text, .to_sec = text, .base_address = 0x100}};

  // All serialization paths should produce the same bytes.
  const auto expected = elf_bytes(elf, &constraints);

  // The file is re-parsed from serialized bytes, so it knows nothing of the growable file it came from.
  const auto check_contents = [&](const auto &in) {
    CHECK(in.header.e_machine == bits::to_underlying(ElfMachineType::EM_PEP10));
    CHECK(in.section_headers.size() == elf.section_headers.size());
    REQUIRE(in.program_headers.size() == 1);
    CHECK(in.program_headers[0].p_vaddr == 0x100);
    CHECK(in.program_headers[0].p_filesz == contents.size());
    CHECK(bytes_of(in.section_data[text]) == contents);
    CHECK(bytes_of(in.segment_data(0)) == contents);
  };

  SECTION("Private memory-mapped region") {
    const auto in = to_input_elf(elf, &constraints);
    REQUIRE(in != nullptr);
    check_contents(*in);
  }
  SECTION("Memory-mapped file") {
    const std::string path = "packed_io_mapped.elf";
    // A longer file from a previous run must not leave a tail behind.
    const std::string junk(expected.size() + 4096, '\xFF');
    std::ofstream(path, std::ios::binary).write(junk.data(), junk.size());
    const auto in = to_input_elf(elf, &constraints, path);
    REQUIRE(in != nullptr);
    check_contents(*in);
    CHECK(file_bytes(path) == expected);
  }
  SECTION("Determine ELF type from file header") {
    const std::string path = "packed_io_sniffed.elf";
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(expected.data()), expected.size());
    auto any = open_input_elf(path);
    REQUIRE(std::holds_alternative<std::unique_ptr<PackedInputElfLE32>>(any));
    check_contents(*std::get<std::unique_ptr<PackedInputElfLE32>>(any));

    const std::string junk = "packed_io_not_elf.bin";
    std::ofstream(junk, std::ios::binary) << "Gibberish not matching ELF magic";
    CHECK_THROWS_AS(open_input_elf(junk), std::runtime_error);
  }
  SECTION("Reject header tables whose entry size does not match the ELF class") {
    // Patch one little-endian u16 header field. Offsets are per ELF TIS Figure 1-3.
    const auto patched = [&](size_t offset, u16 value) {
      std::vector<char> bytes(expected.begin(), expected.end());
      // Room for the oversized table, so the loader cannot fail for lack of bytes.
      bytes.resize(bytes.size() + 1000 * 16, 0);
      bytes[offset] = char(value & 0xFF), bytes[offset + 1] = char(value >> 8);
      return try_open_input_elf(std::make_shared<BufferSource>(std::move(bytes)));
    };
    // e_shentsize and e_phentsize. 1000 bytes per entry would overflow the vectors sized by e_shnum and e_phnum.
    CHECK_FALSE(patched(46, 1000).has_value());
    CHECK_FALSE(patched(42, 1000).has_value());
    CHECK(patched(46, sizeof(PackedElfShdrLE32)).has_value());
  }
  SECTION("Result can be used in an InputElfGroup") {
    auto any = to_input_group(to_input_elf(elf, &constraints));
    const auto &group = *std::get<std::unique_ptr<PackedInputElfGroupLE32>>(any);
    REQUIRE(group.size() == 1);
    const auto loadable = loadable_segments(group);
    REQUIRE(loadable.size() == 1);
    CHECK(loadable[0].second == pepp::core::Interval<u32>(0x100, 0x102));
    CHECK(bytes_of(group.data(loadable[0].first)) == contents);
  }
}
