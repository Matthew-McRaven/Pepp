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
#include <catch.hpp>
#include <map>
#include <vector>
#include "core/math/bitmanip/enums.hpp"

TEST_CASE("RISC-V attributes section", "[scope:core][scope:core.formats][kind:unit][arch:rv]") {
  using namespace pepp::bts;
  using enum RISCVAttributeTag;
  using bits::to_underlying;
  const std::vector<u8> expected{'A', 0x19, 0, 0, 0,   'r', 'i', 's', 'c', 'v', 0,   1,   0x0f,
                                 0,   0,    0, 5, 'r', 'v', '3', '2', 'i', '2', 'p', '1', 0};
  const std::map<u64, RISCVAttributeValue> attributes{{to_underlying(Arch), "rv32i2p1"},
                                                      {to_underlying(UnalignedAccess), u64{0}}};
  BlockStorage section;
  append_riscv_attributes(section, attributes);
  const auto bytes = section.get(0, section.size());
  CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == expected);

  // The tags 40 and 201 are not in the psABI.
  const std::map<u64, RISCVAttributeValue> unknown{{to_underlying(StackAlign), u64{16}}, {40, u64{300}}, {201, "text"}};
  BlockStorage unknown_section;
  append_riscv_attributes(unknown_section, unknown);
  const auto parsed = read_riscv_attributes(unknown_section.get(0, unknown_section.size()));
  REQUIRE(parsed.has_value());
  CHECK(*parsed == unknown);

  // Byte 12 starts the length of the file's attributes.
  auto truncated = expected;
  truncated.pop_back();
  CHECK_FALSE(read_riscv_attributes(truncated).has_value());
  auto short_block = expected;
  short_block[12] = 1;
  CHECK_FALSE(read_riscv_attributes(short_block).has_value());
}
