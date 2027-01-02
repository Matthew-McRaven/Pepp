/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <catch.hpp>
#include <fmt/format.h>
#include <string>
#include "core/arch/riscv/asmb/rv_mnemonics.hpp"
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/driver/asmb_driver.hpp"

namespace {
std::vector<std::string> listing_of(const std::string &source, std::shared_ptr<pepp::tc::MacroTable> macros = nullptr) {
  auto result = pepp::tc::assemble_riscv({.macros = std::move(macros)},
                                         {.listings = {pepp::tc::asmb::ListingKind::Assembler}}, source);
  CAPTURE(source);
  REQUIRE(result.diagnostics.count() == 0);
  return result.listing().value();
}

// {:08X} would print out MSB first rather than LSB, so prefer individual byte access.
std::string object_code_column(ul32 word) {
  auto b = word.bytes_view();
  return fmt::format("{:02X}{:02X}{:02X}{:02X}", b[0], b[1], b[2], b[3]);
}

std::string row(u32 address, u32 word, const std::string &source) {
  return fmt::format("{:08X} {} {}", address, object_code_column(word), source);
}
} // namespace

TEST_CASE("RISCV ASM listing", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  SECTION("address, object code bytes, and source code") {
    const auto word = riscv::ADD.encode(riscv::Values{.rs1 = 2, .rs2 = 3, .rd = 1}).bits();
    const auto rows = listing_of("add x1, x2, x3");
    REQUIRE(rows.size() == 1);
    // Compare hand-built string against our row generator. We will use the row-style for more complex tests.
    CHECK(rows[0] == row(0, word, "         add     x1, x2, x3"));
    CHECK(rows[0] == "00000000 B3003100          add     x1, x2, x3");
  }

  SECTION("listing with continuation rows due to long object code.") {
    const auto rows = listing_of(".ascii \"abcdefghi\"");
    REQUIRE(rows.size() == 3);
    CHECK(rows[0] == "00000000 61626364          .ascii  \"abcdefghi\"");
    CHECK(rows[1] == "         65666768");
    CHECK(rows[2] == "         69");
  }

  SECTION("symbol-only lines show addresses but not object code") {
    const auto word = riscv::ADD.encode(riscv::Values{.rs1 = 2, .rs2 = 3, .rd = 1}).bits();
    const auto rows = listing_of("a: # hi\nb:\nadd x1, x2, x3\nend:");
    const auto bare = [](u32 address, const std::string &source) {
      return fmt::format("{:08X}{:10}{}", address, "", source);
    };
    REQUIRE(rows.size() == 4);
    CHECK(rows[0] == bare(0, "a:" + std::string(33, ' ') + "# hi"));
    CHECK(rows[1] == bare(0, "b:"));
    CHECK(rows[2] == row(0, word, "         add     x1, x2, x3"));
    CHECK(rows[3] == bare(4, "end:"));
  }

  SECTION("a macro's conditionals may be hidden") {
    const auto rows_with = [](bool conditionals) {
      auto macros = std::make_shared<pepp::tc::MacroTable>();
      REQUIRE(macros->insert(std::make_shared<pepp::tc::MacroDefinition>(
          pepp::tc::MacroDefinition{"m", {}, ".if 1\n.byte 1\n.endif", false, conditionals})));
      return listing_of("m", macros);
    };
    CHECK(rows_with(true).size() == 3);
    const auto rows = rows_with(false);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].starts_with("00000000 01 "));
  }
}
