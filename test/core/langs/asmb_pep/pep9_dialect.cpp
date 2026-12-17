/*
 * /Copyright (c) 2026. Stanley Warford, Matthew McRaven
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
#include <memory>
#include <string>
#include <tuple>
#include <variant>
#include <vector>
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/parser_error.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace {
auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pep/9 dialect", "[scope:core][scope:core.langs][kind:unit][arch:pep9]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  using PE = pepp::tc::PepParserError;
  pepp::tc::AsmbContext ctx;
  const auto &dialect = pep::pep9::dialect();
  SECTION("opcodes specific to Pep/9 assemble") {
    static const auto src = R"(STOP
RETTR
NOP0
DECI 0x10,d
STRO 0x20,sf
NOP 5,i
NOTA
)";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(src), std::make_shared<MR>(), dialect);
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    auto addresses = pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
    auto oc = pepp::tc::pepp_to_object_code(diag, addresses, split.grouped_ir, *ctx.symbol_table());
    REQUIRE(oc.section_slices.size() == 1);
    const auto &slice = oc.section_slices[0];
    const auto bytes = slice.get(0, slice.size());
    const std::vector<u8> expected{0x00, 0x02, 0x26, 0x31, 0x00, 0x10, 0x4C, 0x00, 0x20, 0x28, 0x00, 0x05, 0x06};
    CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == expected);
  }
  SECTION("Reject invalid addressing modes for traps") {
    using UE = PE::UnaryError;
    auto [source, expected] =
        GENERATE(std::make_tuple("DECI 1,i", PE::to_string(UE::AddressingMode_InvalidForMnemonic, "I")),
                 std::make_tuple("STRO 1,sx", PE::to_string(UE::AddressingMode_InvalidForMnemonic, "SX")),
                 std::make_tuple("NOP 1,d", PE::to_string(UE::AddressingMode_InvalidForMnemonic, "D")),
                 std::make_tuple("SCALL 1,i", PE::to_string(UE::Mnemonic_Invalid, "SCALL")));
    CAPTURE(source);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(source), std::make_shared<MR>(), dialect);
    p.parse(diag);
    std::vector<std::string> messages;
    for (const auto &[_, diagnostic] : diag) messages.emplace_back(diagnostic.message);
    CHECK(messages == std::vector<std::string>{expected});
  }
  SECTION(".ADDRSS assembles like .WORD") {
    static const auto src = "x: .ADDRSS y\ny: .BYTE 7\n";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(src), std::make_shared<MR>(), dialect);
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    CHECK(pepp::tc::format_source(dialect, results[0].get()) == pepp::tc::format_as_columns("x:", ".ADDRSS", "y", ""));
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    auto addresses = pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
    auto oc = pepp::tc::pepp_to_object_code(diag, addresses, split.grouped_ir, *ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    const auto &slice = oc.section_slices[0];
    const auto bytes = slice.get(0, slice.size());
    CHECK(std::vector<u8>(bytes.begin(), bytes.end()) == std::vector<u8>{0x00, 0x02, 0x07});
  }
  SECTION(".ADDRSS requires a symbol") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".ADDRSS 5\n"), std::make_shared<MR>(), dialect);
    p.parse(diag);
    std::vector<std::string> messages;
    for (const auto &[_, diagnostic] : diag) messages.emplace_back(diagnostic.message);
    CHECK(messages == std::vector<std::string>{PE::to_string(PE::NullaryError::Argument_ExpectedIdentifier)});
  }
}

TEST_CASE("Pep/9 .BURN", "[scope:core][scope:core.langs][kind:unit][arch:pep9]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  using PE = pepp::tc::PepParserError;
  pepp::tc::AsmbContext ctx;
  const auto &dialect = pep::pep9::dialect();
  SECTION(".BURN defines a symbol for the linker") {
    static const auto src = "a: .BLOCK 2\n.BURN 0xFFFF\nb: .BYTE 1\nc: .WORD 2\n";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(src), std::make_shared<MR>(), dialect);
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    CHECK(pepp::tc::format_source(dialect, results[1].get()) == pepp::tc::format_as_columns("", ".BURN", "0xFFFF", ""));
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    (void)pepp::tc::pepp_assign_addresses(diag, split.grouped_ir);
    CHECK(diag.count() == 0);
    const auto address = [&](const char *name) { return ctx.symbol_table()->get(name).value()->value->value()(); };
    CHECK(address("a") == 0);
    CHECK(address("b") == 2);
    CHECK(address("c") == 3);
    CHECK(address(".BURN") == 0xFFFF);
    CHECK(ctx.symbol_table()->get(".BURN").value()->binding == pepp::core::symbol::Binding::Global);
  }
  SECTION("Lines before .BURN show no object code") {
    static const auto src = "a: .BLOCK 2\n.BURN 0xFFFF\nb: .BYTE 1\n";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(src), std::make_shared<MR>(), dialect);
    auto code = pepp::tc::parser::flatten_macros(ctx, p.parse(diag));
    (void)pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    using namespace bits;
    CHECK(any(code[0]->line_flags & pepp::tc::LineFlag::ObjectCodeSuppressed));
    CHECK(!any(code[1]->line_flags & pepp::tc::LineFlag::ObjectCodeSuppressed));
    CHECK(!any(code[2]->line_flags & pepp::tc::LineFlag::ObjectCodeSuppressed));
    const pepp::tc::FormattingConfig formatting{.listings = {pepp::tc::ListingKind::Assembler}};
    auto result = pepp::tc::assemble_pep9(pepp::tc::Pep9DriverConfig{}, formatting, src);
    REQUIRE(result.ok());
    const auto listing = result.listing();
    REQUIRE(listing.has_value());
    REQUIRE(!listing->empty());
    const auto row = fmt::format("{:04X}  {:<6} {}", 0, "", pepp::tc::format_source(dialect, code[0].get()));
    CHECK((*listing)[0] == row);
  }
  SECTION("At most one .BURN") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BURN 0xFFFF\n.BURN 0xFFFF\n"), std::make_shared<MR>(), dialect);
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 0);
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    CHECK(diag.count() == 1);
  }
  SECTION(".BURN requires a hex argument") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BURN 65535\n"), std::make_shared<MR>(), dialect);
    p.parse(diag);
    std::vector<std::string> messages;
    for (const auto &[_, diagnostic] : diag) messages.emplace_back(diagnostic.message);
    CHECK(messages == std::vector<std::string>{PE::to_string(PE::NullaryError::Argument_ExpectedHex)});
  }
}

TEST_CASE("Pep/9 driver", "[scope:core][scope:core.langs][kind:int][arch:pep9]") {
  static const auto src = "x: .BLOCK 1\n.BURN 0xFFFF\nSTOP\n.ADDRSS x\n.END\n";
  auto result = pepp::tc::assemble_pep9(pepp::tc::Pep9DriverConfig{}, pepp::tc::FormattingConfig{}, src);
  for (const auto &[_, diagnostic] : result.diagnostics) UNSCOPED_INFO(diagnostic.message);
  REQUIRE(result.ok());
  const auto machine = std::visit([](const auto &file) { return u16(file->header.e_machine); }, result.elf()->elf);
  CHECK(machine == bits::to_underlying(pepp::bts::ElfMachineType::EM_PEP9));
}
