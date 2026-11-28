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

#include <catch.hpp>
#include <string_view>
#include <tuple>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/ir_value/numeric.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
static auto data = [](auto str) { return pepp::tc::support::SeekableData{str}; };
static const auto ex1 = R"(.ORG 0xfeed
.WORD 10
.WORD 20
)";
static const auto ex2 = R"(.WORD 10
.ORG 0xfeed
.WORD 20
)";
static const auto ex3 = R"(.WORD 5
.WORD 10
.SECTION ".text2", "rwx"
.ORG 0xfeed
.WORD 20
)";
static const auto ex4 = R"(.WORD 5
.WORD 10
.SECTION ".text2", "rwx"
.BLOCK 15
.ORG 0xfeed
.WORD 20
)";
} // namespace

// TODO: Hidden because sections before a .ORG are no longer placed backward from it. Rewrite for section-relative .ORG.
TEST_CASE("Pepp ASM codegen .ORG address assignment",
          "[.][scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using MR = pepp::tc::MacroRegistry;
  using namespace pepp::tc;
  SECTION("One section, .ORG at front") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(ex1), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    auto code = pepp::tc::parser::flatten_macros(results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code);
    CHECK(diag.count() == 0);
    auto &sections = result.grouped_ir;
    auto addresses = pepp::tc::pepp_assign_addresses(diag, sections);
    CHECK(sections.size() == 1);

    CHECK(sections[0].first.name == ".text");
    CHECK(sections[0].second.size() == 3);
    auto s0 = sections[0].second;
    CHECK(addresses.find(&*s0[0]) == addresses.end());
    CHECK(addresses.at(&*s0[1]).address == 0xfeed);
    CHECK(addresses.at(&*s0[2]).address == 0xfeed + 2);
  }
  SECTION("One section, .ORG in middle") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(ex2), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    auto code = pepp::tc::parser::flatten_macros(results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code);
    CHECK(diag.count() == 0);
    auto &sections = result.grouped_ir;
    auto addresses = pepp::tc::pepp_assign_addresses(diag, sections);
    CHECK(sections.size() == 1);

    CHECK(sections[0].first.name == ".text");
    CHECK(sections[0].second.size() == 3);
    auto s0 = sections[0].second;
    CHECK(addresses.at(&*s0[0]).address == 0xfeed - 2);
    CHECK(addresses.find(&*s0[1]) == addresses.end());
    CHECK(addresses.at(&*s0[2]).address == 0xfeed);
  }
  SECTION("Two sections, .ORG at start of second section") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(ex3), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 5);
    auto code = pepp::tc::parser::flatten_macros(results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code);
    CHECK(diag.count() == 0);
    auto &sections = result.grouped_ir;
    auto addresses = pepp::tc::pepp_assign_addresses(diag, sections);
    CHECK(sections.size() == 2);

    CHECK(sections[0].first.name == ".text");
    CHECK(sections[0].second.size() == 2);
    auto s0 = sections[0].second;
    CHECK(addresses.at(&*s0[0]).address == 0xfeed - 4);
    CHECK(addresses.at(&*s0[1]).address == 0xfeed - 2);
    // Placed backward from the .ORG, but its bounds must still be [first byte, one past the last) like a forward
    // section, since the ELF writer uses low_address as the section's address. Pep/10's OS vectors depend on this.
    CHECK(sections[0].first.low_address == 0xfeed - 4);
    CHECK(sections[0].first.high_address == 0xfeed);

    CHECK(sections[1].first.name == ".text2");
    CHECK(sections[1].second.size() == 3);
    auto s1 = sections[1].second;
    CHECK(addresses.find(&*s1[0]) == addresses.end());
    CHECK(addresses.find(&*s1[1]) == addresses.end());
    CHECK(addresses.at(&*s1[2]).address == 0xfeed);
    CHECK(sections[1].first.low_address == 0xfeed);
  }
  SECTION("Two sections, .ORG in middle of second section") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(ex4), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 6);
    auto code = pepp::tc::parser::flatten_macros(results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code);
    CHECK(diag.count() == 0);
    auto &sections = result.grouped_ir;
    auto addresses = pepp::tc::pepp_assign_addresses(diag, sections);
    CHECK(sections.size() == 2);

    CHECK(sections[0].first.name == ".text");
    CHECK(sections[0].second.size() == 2);
    auto s0 = sections[0].second;
    CHECK(addresses.at(&*s0[0]).address == 0xfeed - 19);
    CHECK(addresses.at(&*s0[1]).address == 0xfeed - 17);

    CHECK(sections[1].first.name == ".text2");
    CHECK(sections[1].second.size() == 4);
    auto s1 = sections[1].second;
    CHECK(addresses.find(&*s1[0]) == addresses.end());
    CHECK(addresses.at(&*s1[1]).address == 0xfeed - 15);
    CHECK(addresses.find(&*s1[2]) == addresses.end());
    CHECK(addresses.at(&*s1[3]).address == 0xfeed);
  }
  SECTION("A section may have only one .ORG") {
    const auto [src, errors] = GENERATE(
        std::make_tuple(".ORG 0x0010\n.WORD 1\n.ORG 0x0020\n.WORD 2\n", size_t{1}),
        // Re-opening a section continues the same section.
        std::make_tuple(".ORG 0x0010\n.SECTION \"b\", \"rw\"\n.SECTION \".text\", \"rwx\"\n.ORG 0x0020\n", size_t{1}),
        std::make_tuple(".ORG 0x0010\n.WORD 1\n.SECTION \"b\", \"rw\"\n.ORG 0x0020\n.WORD 2\n", size_t{0}));
    CAPTURE(src);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(src), std::make_shared<MR>());
    auto code = pepp::tc::parser::flatten_macros(p.parse(diag));
    REQUIRE(diag.count() == 0);
    (void)pepp::tc::pepp_split_to_sections(diag, code);
    CHECK(diag.count(pepp::tc::Severity::Fatal) == errors);
  }
}

TEST_CASE("Pepp ASM codegen, .ORG always increases", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(data(".ORG 0x10\na: .BYTE 1\n.SECTION \"data\", \"rw\"\n.BLOCK 4\n.ORG 0x0002\nb: .BYTE 2\n"),
                  std::make_shared<MR>());
  auto code = pepp::tc::parser::flatten_macros(p.parse(diag));
  auto split = pepp::tc::pepp_split_to_sections(diag, code);
  REQUIRE(diag.count() == 0);
  (void)pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
  // Each section has its own location counter from 0. .ORG may not decrease counter.
  const auto address = [&](const char *name) { return p.symbol_table()->get(name).value()->value->value()(); };
  CHECK(address("a") == 0x10);
  CHECK(address("b") == 0x4);
  REQUIRE(diag.count() == 1);
  CHECK(diag.cbegin()->second.message == "cannot move location counter backwards (from 0x4 to 0x2)");
  CHECK(diag.cbegin()->second.severity == pepp::tc::Severity::Error);
}

TEST_CASE("Pepp ASM codegen character operands",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  // A character in a field wider than a byte is a small integer, so it is right-aligned: 'A' as an operand is 0x0041.
  static const auto src = R"(LDBA 'A',i
CPBA '+',i
)";
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(data(src), std::make_shared<MR>());
  auto results = p.parse(diag);
  REQUIRE(diag.count() == 0);
  auto code = pepp::tc::parser::flatten_macros(results);
  auto result = pepp::tc::pepp_split_to_sections(diag, code);
  REQUIRE(diag.count() == 0);
  auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
  auto oc = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir);
  REQUIRE(oc.section_slices.size() == 1);

  const auto &slice = oc.section_slices[0];
  const auto bytes = slice.get(0, slice.size());
  const auto immediate = [](std::string_view name) {
    const auto [first, last] = pep::pep10::dialect().alternatives(name);
    return first->second.encode(pep::AddrMode::I);
  };
  const std::vector<u8> expected{immediate("LDBA"), 0x00, 'A', immediate("CPBA"), 0x00, '+'};
  CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == expected);
}

TEST_CASE("Pepp ASM codegen character literals", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(data(".BYTE 'U'\n.WORD 'A'\n"), std::make_shared<MR>());
  auto code = pepp::tc::parser::flatten_macros(p.parse(diag));
  auto result = pepp::tc::pepp_split_to_sections(diag, code);
  auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
  auto oc = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir);
  REQUIRE(diag.count() == 0);
  const auto &slice = oc.section_slices[0];
  const auto bytes = slice.get(0, slice.size());
  CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == std::vector<u8>{'U', 0x00, 'A'});
}

TEST_CASE("Pepp ASM codegen object code size", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  const auto assemble = [](const char *txt, pepp::tc::DiagnosticTable &diag) {
    auto p = Parser(data(txt), std::make_shared<MR>());
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    auto code = pepp::tc::parser::flatten_macros(results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code);
    REQUIRE(diag.count() == 0);
    auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
    (void)pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir);
  };
  SECTION("0x1'0000 bytes is illegal") {
    pepp::tc::DiagnosticTable diag;
    assemble(".BLOCK 0xFFFF\n.WORD 0", diag);
    REQUIRE(diag.count() == 1);
    CHECK(diag.begin()->second.message == "Object code must fit within 65536 bytes.");
  }
}
