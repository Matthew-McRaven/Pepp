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

#include <algorithm>
#include <catch.hpp>
#include <elfio/elfio.hpp>
#include <sstream>
#include <string>
#include <vector>
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"

namespace {
// A section with a known address and size.
struct Spec {
  std::string name;
  bool r, w, x, z;
  u32 low, size;
  u16 align = 1;
};

// Returns the bytes of a file with one section per spec, whose program headers come from group_load_segments.
std::vector<u8> laid_out(const std::vector<Spec> &specs, u64 max_page_size = 1, u64 sizeof_headers = 0) {
  using namespace pepp::bts;
  PackedGrowableElfBE32 elf(ElfFileType::ET_EXEC, ElfMachineType::EM_PEP10, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  const auto from = static_cast<u16>(elf.section_headers.size());
  for (const auto &spec : specs) {
    const auto type = spec.z ? SectionTypes::SHT_NOBITS : SectionTypes::SHT_PROGBITS;
    const auto index = add_named_section(elf, spec.name, type);
    auto &header = elf.section_headers[index];
    u32 flags = bits::to_underlying(SectionFlags::SHF_ALLOC);
    if (spec.w) flags |= bits::to_underlying(SectionFlags::SHF_WRITE);
    if (spec.x) flags |= bits::to_underlying(SectionFlags::SHF_EXECINSTR);
    header.sh_flags = flags;
    header.sh_addr = spec.low, header.sh_addralign = spec.align;
    if (spec.z) header.sh_size = spec.size;
    else {
      const std::vector<u8> bytes(spec.size, 0xAA);
      elf.section_data[index]->append(bits::span<const u8>(bytes));
    }
  }
  std::vector<SegmentLayoutConstraint> constraints;
  const auto to = static_cast<u16>(elf.section_headers.size());
  for (const auto &[flags, constraint] : group_load_segments(elf, from, to, max_page_size)) {
    elf.add_segment(SegmentType::PT_LOAD, flags);
    constraints.push_back(constraint);
  }
  constraints.front().sizeof_headers = sizeof_headers;
  return elf_bytes(elf, &constraints);
}

struct Segment {
  u32 flags;
  u64 vaddr, filesz, memsz, align, offset;
};

std::vector<Segment> segments_of(const std::vector<u8> &bytes) {
  std::istringstream in(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
  ELFIO::elfio elf;
  REQUIRE(elf.load(in));
  std::vector<Segment> ret;
  for (const auto &seg : elf.segments) {
    REQUIRE(seg->get_type() == ELFIO::PT_LOAD);
    ret.push_back({seg->get_flags(), seg->get_virtual_address(), seg->get_file_size(), seg->get_memory_size(),
                   seg->get_align(), seg->get_offset()});
    const auto align = std::max<u64>(ret.back().align, 1);
    CHECK(ret.back().offset % align == ret.back().vaddr % align);
    CHECK(ret.back().memsz > 0);
  }
  return ret;
}
} // namespace

TEST_CASE("Segments derive from sections", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  constexpr u32 rx = 5, rw = 6; // PF_R | PF_X, PF_R | PF_W

  SECTION("Contiguous sections of same flags combine into one segment") {
    auto result = laid_out({{"a", true, false, true, false, 0, 3}, {"b", true, false, true, false, 3, 3}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 1);
    CHECK(segs[0].flags == rx);
    CHECK(segs[0].vaddr == 0);
    CHECK(segs[0].filesz == 6);
    CHECK(segs[0].memsz == 6);
  }

  SECTION("Sections without matching flags are not combined.") {
    auto result = laid_out({{"a", true, false, true, false, 0, 3}, {"b", true, true, false, false, 3, 2}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 2);
    CHECK(segs[0].flags == rx);
    CHECK(segs[1].flags == rw);
  }

  SECTION("A trailing NOBITS shares the segment with sections before it") {
    auto result = laid_out({{"data", true, true, false, false, 0, 2}, {"bss", true, true, false, true, 2, 8}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 1);
    // The loader zero-fills what p_filesz does not cover.
    CHECK(segs[0].filesz == 2);
    CHECK(segs[0].memsz == 10);
  }

  SECTION("File data after a NOBITS starts a new segment") {
    auto result = laid_out({{"data", true, true, false, false, 0, 2},
                              {"bss", true, true, false, true, 2, 4},
                              {"more", true, true, false, false, 6, 2}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 2);
    CHECK(segs[1].vaddr == 6);
  }

  SECTION("Small gaps between sections do not start a new segment") {
    // mid ends at 0x102. Start far 1 byte beyond the maximum gap, causing it to start a new segment.
    const u32 far = 0x102 + pepp::bts::DEFAULT_MAX_PTLOAD_GAP + 1;
    auto result = laid_out({{"lo", true, true, false, false, 0x10, 2},
                              {"mid", true, true, false, false, 0x100, 2},
                              {"hi", true, true, false, false, far, 2}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 2);
    CHECK(segs[0].filesz == 0xF2);
    CHECK(segs[0].memsz == 0xF2);
    CHECK(segs[1].vaddr == far);
    CHECK(segs[1].filesz == 2);
  }

  SECTION("Alignment/padding does not break contiguity") {
    auto result = laid_out({{"a", true, false, true, false, 0, 3}, {"b", true, false, true, false, 4, 2, 4}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 1);
    // The strictest member sets the segment's alignment.
    CHECK(segs[0].align == 4);
    CHECK(segs[0].memsz == 6);
  }

  SECTION("An empty section don't start a segment") {
    auto result = laid_out({{"text", true, true, true, false, 0, 4},
                              {"empty", true, true, false, false, 4, 0},
                              {"data", true, true, false, false, 4, 2}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 2);
    CHECK(segs[1].vaddr == 4);
    CHECK(segs[1].memsz == 2);
  }

  SECTION("An empty section joins a segment it fits in") {
    auto result = laid_out({{"a", true, true, false, false, 0, 2},
                              {"empty", true, true, false, false, 2, 0},
                              {"b", true, true, false, false, 2, 2}});
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 1);
    CHECK(segs[0].memsz == 4);
  }

  SECTION("Sections sharing a page share a segment") {
    // rodata lies past the maximum gap, but on text's last page.
    auto result = laid_out({{"text", true, false, true, false, 0x10000, 4},
                            {"rodata", true, false, false, false, 0x10FF0, 0x10},
                            {"data", true, true, false, false, 0x11000, 2}},
                           0x1000);
    const auto segs = segments_of(result);
    REQUIRE(segs.size() == 2);
    CHECK(segs[0].flags == rx);
    CHECK(segs[0].filesz == 0x1000);
    CHECK(segs[0].align == 0x1000);
    CHECK(segs[1].flags == rw);
    CHECK(segs[1].vaddr == 0x11000);
  }
}

TEST_CASE("Headers which do not fit before the first section",
          "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  const Spec fits{"text", true, false, true, false, 0x100, 4}, low{"text", true, false, true, false, 0x40, 4};
  // An ELF32 header and one program header take 52 + 32 bytes.
  CHECK(segments_of(laid_out({fits}, 1, 84)).front().offset == 0);
  CHECK_THROWS_AS(laid_out({fits}, 1, 83), std::logic_error);
  CHECK_THROWS_AS(laid_out({low}, 1, 84), std::logic_error);
}
