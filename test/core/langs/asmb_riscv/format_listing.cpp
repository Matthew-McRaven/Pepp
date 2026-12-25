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
#include <array>
#include <catch.hpp>
#include <fmt/format.h>
#include <string>
#include "core/arch/riscv/asmb/rv_mnemonics.hpp"
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_riscv/codegen.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "core/langs/asmb_riscv/text_format.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };

// Assemble a program, then list it from its ELF. Addresses are offsets in its only section.
// Failure to assemble terminates test.
std::vector<std::string> listing_of(const std::string &source,
                                    std::shared_ptr<pepp::tc::MacroRegistry> macros = nullptr) {
  pepp::tc::DiagnosticTable diag;
  pepp::tc::AsmbContext ctx(std::move(macros));
  auto parser = pepp::tc::parser::RISCVParser(ctx, data(source));
  auto lines = pepp::tc::parser::flatten_macros(ctx, parser.parse(diag));
  CAPTURE(source);
  REQUIRE(diag.count() == 0);
  auto split = pepp::tc::riscv_split_to_sections(diag, lines);
  REQUIRE(diag.count() == 0);
  auto &sections = split.grouped_ir;
  REQUIRE(sections.size() == 1);
  const auto addresses = pepp::tc::riscv_assign_addresses(diag, sections, *ctx.symbol_table());
  const auto object_code = pepp::tc::riscv_to_object_code(diag, addresses, sections, *ctx.symbol_table());
  REQUIRE(diag.count() == 0);
  const auto format = [](const pepp::tc::MachineIR &line) { return pepp::tc::riscv_format_source(&line); };
  const auto layout = pepp::tc::layout_listing(pepp::tc::ListingKind::Assembler, pepp::tc::riscv_listing_style,
                                               "listing", lines, addresses, format);
  const auto listings = bits::span<const pepp::tc::Listing>(&layout, 1);
  auto elf = pepp::tc::riscv_to_elf(sections, addresses, object_code, *ctx.symbol_table(), {}, {}, listings);
  auto listing = pepp::tc::format_listing(pepp::tc::to_input_elf(elf), layout);
  REQUIRE(listing.has_value());
  return *listing;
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

TEST_CASE("RISCV ASM listing", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:riscv]") {
  SECTION("address, object code bytes, and source code") {
    const auto word = riscv::ADD.encode(riscv::Values{.rs1 = 2, .rs2 = 3, .rd = 1}).bits();
    const auto rows = listing_of("add x1, x2, x3");
    REQUIRE(rows.size() == 1);
    // Compare hand-built string against our row generator. We will use the row-style for more complex tests.
    CHECK(rows[0] == row(0, word, "         add     x1, x2, x3"));
    CHECK(rows[0] == "00000000 B3003100          add     x1, x2, x3");
  }

  SECTION("addresses advance by one instruction per row") {
    const auto rows = listing_of("add x1, x2, x3\nsub x4, x5, x6\nlw x7, 8(x8)\n");
    REQUIRE(rows.size() == 3);
    const std::array<u32, 3> words{{
        riscv::ADD.encode(riscv::Values{.rs1 = 2, .rs2 = 3, .rd = 1}).bits(),
        riscv::SUB.encode(riscv::Values{.rs1 = 5, .rs2 = 6, .rd = 4}).bits(),
        riscv::LW.encode(riscv::Values{.rs1 = 8, .rd = 7, .imm = 8}).bits(),
    }};
    for (std::size_t i = 0; i < rows.size(); ++i) {
      CAPTURE(i, rows[i]);
      // Address column contains starts from correct offset.
      CHECK(rows[i].starts_with(fmt::format("{:08X} ", 4 * i)));
      // Object code column agrees with the instruction encoding.
      CHECK(rows[i].substr(9, 8) == object_code_column(words[i]));
    }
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
      auto macros = std::make_shared<pepp::tc::MacroRegistry>();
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
