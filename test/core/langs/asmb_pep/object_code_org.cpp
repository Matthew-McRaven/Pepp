/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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

#include <string_view>
#include <vector>
#include "assemble.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"

namespace {
using asmb_test::assemble;
using asmb_test::bytes_of;
using asmb_test::value_of;
} // namespace

TEST_CASE("Pepp ASM object code .ORG and .ALIGN pad to an offset",
          "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  // A section may have several .ORGs, and each section counts from 0. The second .ALIGN needs no padding.
  auto result = assemble(".WORD 10\nd:\n.ORG 0x0008\na: .WORD 20\n.ORG 0x000C\n"
                         ".SECTION \"b\", \"rw\"\n.ORG 0x0004\nb: .BYTE 1\n"
                         ".ALIGN 16\nc: .ALIGN 2\n.BYTE 2\n");
  REQUIRE(result.diagnostics.count() == 0);
  CHECK(value_of(result, "a") == 8);
  CHECK(value_of(result, "b") == 4);
  CHECK(value_of(result, "c") == 16);
  // A .ORG pads after the labels above it.
  const auto *d = location_of(*result.context->symbol_table().get("d"));
  REQUIRE(d);
  CHECK(d->address == 2);
  CHECK(d->size == 0);
  // The padding is zeros, so offsets into the object code equal addresses.
  CHECK(bytes_of(result, ".text") == std::vector<u8>{0, 10, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0});
  CHECK(bytes_of(result, "b") == std::vector<u8>{0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2});
}

TEST_CASE("Pepp ASM object code, .ORG always increases", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  const auto result = assemble(".ORG 0x10\na: .BYTE 1\n.SECTION \"data\", \"rw\"\n.BLOCK 4\n.ORG 0x0002\nb: .BYTE 2\n");
  // Each section has its own location counter from 0. .ORG may not decrease counter.
  CHECK(value_of(result, "a") == 0x10);
  CHECK(value_of(result, "b") == 0x4);
  REQUIRE(result.diagnostics.count() == 1);
  const auto &diagnostic = result.diagnostics.cbegin()->second;
  CHECK(diagnostic.message == "cannot move location counter backwards (from 0x4 to 0x2)");
  CHECK(diagnostic.severity == pepp::tc::Severity::Error);
}

TEST_CASE("Pepp ASM object code character operands and literals",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  // A character in a field wider than a byte is a small integer, so it is right-aligned: 'A' as an operand is 0x0041.
  auto operands = assemble("LDBA 'A',i\nCPBA '+',i\n");
  const auto immediate = [](std::string_view name) {
    const auto [first, last] = pep::pep10::dialect().alternatives(name);
    return pep::encode(*first->second.row, pep::AddrMode::I);
  };
  CHECK(bytes_of(operands, ".text") == std::vector<u8>{immediate("LDBA"), 0x00, 'A', immediate("CPBA"), 0x00, '+'});
  auto literals = assemble(".BYTE 'U'\n.WORD 'A'\n");
  CHECK(bytes_of(literals, ".text") == std::vector<u8>{'U', 0x00, 'A'});
}

TEST_CASE("Pepp ASM object code size", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  // 0x1'0001 bytes is illegal.
  const auto result = assemble(".BLOCK 0xFFFF\n.WORD 0");
  REQUIRE(result.diagnostics.count() == 1);
  CHECK(result.diagnostics.cbegin()->second.message == "object code must fit within 65536 bytes.");
  // Pep has no special sections, so changed flags are fatal even for .data.
  const auto changed = assemble(".SECTION \".data\", \"rw\"\n.SECTION \".data\", \"rwx\"\n");
  CHECK(changed.diagnostics.count(pepp::tc::Severity::Fatal) == 1);
}
