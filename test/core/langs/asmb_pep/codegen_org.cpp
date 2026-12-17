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
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_value/numeric.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pepp ASM codegen .ORG pads to an offset", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;
  // A section may have several .ORGs, and each section counts from 0.
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx,
                  data(".WORD 10\n.ORG 0x0008\na: .WORD 20\n.ORG 0x000C\n"
                       ".SECTION \"b\", \"rw\"\n.ORG 0x0004\nb: .BYTE 1\n"),
                  std::make_shared<MR>());
  auto code = pepp::tc::parser::flatten_macros(ctx, p.parse(diag));
  auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
  auto addresses = pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
  const auto object_code = pepp::tc::pepp_to_object_code(diag, addresses, split.grouped_ir, *ctx.symbol_table());
  REQUIRE(diag.count() == 0);
  const auto address = [&](const char *name) { return ctx.symbol_table()->get(name).value()->value->value()(); };
  CHECK(address("a") == 8);
  CHECK(address("b") == 4);
  // The padding is zeros, so offsets into the object code equal addresses.
  const auto bytes_of = [&](size_t it) {
    const auto bytes = object_code.section_slices.at(it).get(0, object_code.section_slices.at(it).size());
    return std::vector<u8>(bytes.begin(), bytes.end());
  };
  CHECK(bytes_of(0) == std::vector<u8>{0, 10, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0});
  CHECK(bytes_of(1) == std::vector<u8>{0, 0, 0, 0, 1});
}

TEST_CASE("Pepp ASM codegen, .ORG always increases", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(".ORG 0x10\na: .BYTE 1\n.SECTION \"data\", \"rw\"\n.BLOCK 4\n.ORG 0x0002\nb: .BYTE 2\n"),
                  std::make_shared<MR>());
  auto code = pepp::tc::parser::flatten_macros(ctx, p.parse(diag));
  auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
  REQUIRE(diag.count() == 0);
  (void)pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
  // Each section has its own location counter from 0. .ORG may not decrease counter.
  const auto address = [&](const char *name) { return ctx.symbol_table()->get(name).value()->value->value()(); };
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
  pepp::tc::AsmbContext ctx;
  // A character in a field wider than a byte is a small integer, so it is right-aligned: 'A' as an operand is 0x0041.
  static const auto src = R"(LDBA 'A',i
CPBA '+',i
)";
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(src), std::make_shared<MR>());
  auto results = p.parse(diag);
  REQUIRE(diag.count() == 0);
  auto code = pepp::tc::parser::flatten_macros(ctx, results);
  auto result = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
  REQUIRE(diag.count() == 0);
  auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
  auto oc = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir, *ctx.symbol_table());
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
  pepp::tc::AsmbContext ctx;
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(".BYTE 'U'\n.WORD 'A'\n"), std::make_shared<MR>());
  auto code = pepp::tc::parser::flatten_macros(ctx, p.parse(diag));
  auto result = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
  auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
  auto oc = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir, *ctx.symbol_table());
  REQUIRE(diag.count() == 0);
  const auto &slice = oc.section_slices[0];
  const auto bytes = slice.get(0, slice.size());
  CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == std::vector<u8>{'U', 0x00, 'A'});
}

TEST_CASE("Pepp ASM codegen object code size", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  const auto assemble = [](const char *txt, pepp::tc::DiagnosticTable &diag) {
    pepp::tc::AsmbContext ctx;
    auto p = Parser(ctx, data(txt), std::make_shared<MR>());
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto result = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
    (void)pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir, *ctx.symbol_table());
  };
  SECTION("0x1'0000 bytes is illegal") {
    pepp::tc::DiagnosticTable diag;
    assemble(".BLOCK 0xFFFF\n.WORD 0", diag);
    REQUIRE(diag.count() == 1);
    CHECK(diag.begin()->second.message == "Object code must fit within 65536 bytes.");
  }
}
