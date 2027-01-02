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
#include <fmt/format.h>
#include <memory>
#include <string>
#include <tuple>
#include <variant>
#include <vector>
#include "asmb_parser.hpp"
#include "assemble.hpp"
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/parser_error.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace {
using asmb_test::assemble;
using asmb_test::bytes_of;
using asmb_test::parse;
using asmb_test::parse_errors;
using asmb_test::value_of;
} // namespace

TEST_CASE("Pep/9 dialect", "[scope:core][scope:core.langs][kind:unit][arch:pep9][!throws]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  namespace asmb = pepp::tc::asmb;
  pepp::tc::asmb::Context ctx;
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
    auto result = assemble<pepp::tc::Pep9DriverOptions>(src);
    const std::vector<u8> expected{0x00, 0x02, 0x26, 0x31, 0x00, 0x10, 0x4C, 0x00, 0x20, 0x28, 0x00, 0x05, 0x06};
    CHECK(bytes_of(result, ".text") == expected);
  }
  SECTION("Reject invalid addressing modes, mnemonics and directives") {
    using UE = asmb::UnaryError;
    auto [source, expected] =
        GENERATE(std::make_tuple("DECI 1,i", asmb::to_string(UE::AddressingMode_InvalidForMnemonic, "I")),
                 std::make_tuple("STRO 1,sx", asmb::to_string(UE::AddressingMode_InvalidForMnemonic, "SX")),
                 std::make_tuple("NOP 1,d", asmb::to_string(UE::AddressingMode_InvalidForMnemonic, "D")),
                 std::make_tuple("SCALL 1,i", asmb::to_string(UE::Mnemonic_Invalid, "SCALL")),
                 std::make_tuple(".IF 1", asmb::to_string(UE::Directive_Invalid, "IF")));
    CAPTURE(source);
    CHECK(parse_errors<Parser>(ctx, source, dialect) == std::vector<std::string>{"1: " + expected});
  }
  SECTION(".ADDRSS assembles like .WORD") {
    static const auto src = "x: .ADDRSS y\ny: .BYTE 7\n";
    const auto results = parse<Parser>(ctx, src, dialect);
    CHECK(pepp::tc::asmb_pep::format_source(dialect, results[0]) ==
          pepp::tc::asmb_pep::format_as_columns("x:", ".ADDRSS", "y", ""));
    auto result = assemble<pepp::tc::Pep9DriverOptions>(src);
    CHECK(bytes_of(result, ".text") == std::vector<u8>{0x00, 0x02, 0x07});
  }
  SECTION(".ADDRSS requires a symbol") {
    CHECK(parse_errors<Parser>(ctx, ".ADDRSS 5\n", dialect) ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Argument_ExpectedIdentifier)});
  }
}

TEST_CASE("Pep/9 .BURN", "[scope:core][scope:core.langs][kind:unit][arch:pep9]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  pepp::tc::asmb::Context ctx;
  const auto &dialect = pep::pep9::dialect();
  SECTION(".BURN defines a symbol for the linker") {
    static const auto src = "a: .BLOCK 2\n.BURN 0xFFFF\nb: .BYTE 1\nc: .WORD 2\n";
    const auto results = parse<Parser>(ctx, src, dialect);
    CHECK(pepp::tc::asmb_pep::format_source(dialect, results[1]) ==
          pepp::tc::asmb_pep::format_as_columns("", ".BURN", "0xFFFF", ""));
    const auto result = assemble<pepp::tc::Pep9DriverOptions>(src);
    CHECK(result.diagnostics.count() == 0);
    CHECK(value_of(result, "a") == 0);
    CHECK(value_of(result, "b") == 2);
    CHECK(value_of(result, "c") == 3);
    CHECK(value_of(result, ".BURN") == 0xFFFF);
    const auto *entry = result.context->symbol_table().get(".BURN");
    CHECK(entry->binding == pepp::core::symbol::Binding::Global);
  }
  SECTION("Lines before .BURN show no object code") {
    static const auto src = "a: .BLOCK 2\n.BURN 0xFFFF\nb: .BYTE 1\n";
    pepp::tc::DiagnosticTable diag;
    auto code = pepp::tc::asmb::flatten_macros(ctx, parse<Parser>(ctx, src, dialect));
    (void)pepp::tc::asmb_pep::split_to_sections(diag, code, ctx.symbol_table());
    REQUIRE(diag.count() == 0);
    using namespace bits;
    CHECK(any(code[0]->line_flags & pepp::tc::MachineIR::Flags::ObjectCodeSuppressed));
    CHECK(!any(code[1]->line_flags & pepp::tc::MachineIR::Flags::ObjectCodeSuppressed));
    CHECK(!any(code[2]->line_flags & pepp::tc::MachineIR::Flags::ObjectCodeSuppressed));
    const pepp::tc::FormattingOptions formatting{.listings = {pepp::tc::asmb::ListingKind::Assembler}};
    auto result = assemble<pepp::tc::Pep9DriverOptions>(src, formatting);
    REQUIRE(result.ok());
    const auto listing = result.listing();
    REQUIRE(listing.has_value());
    REQUIRE(!listing->empty());
    const auto row = fmt::format("{:04X}  {:<6} {}", 0, "", pepp::tc::asmb_pep::format_source(dialect, code[0]));
    CHECK((*listing)[0] == row);
  }
  SECTION("At most one .BURN") {
    const auto results = parse<Parser>(ctx, ".BURN 0xFFFF\n.BURN 0xFFFF\n", dialect);
    pepp::tc::DiagnosticTable diag;
    auto code = pepp::tc::asmb::flatten_macros(ctx, results);
    pepp::tc::asmb_pep::split_to_sections(diag, code, ctx.symbol_table());
    CHECK(diag.count() == 1);
  }
}

TEST_CASE("Pep/9 .BURN rejects decimal and oversized arguments",
          "[scope:core][scope:core.langs][kind:unit][arch:pep9][!throws]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  namespace asmb = pepp::tc::asmb;
  pepp::tc::asmb::Context ctx;
  const auto &dialect = pep::pep9::dialect();
  CHECK(parse_errors<Parser>(ctx, ".BURN 65535\n.BURN 0x10005\n", dialect) ==
        std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Argument_ExpectedHex),
                                 "2: " + asmb::to_string(asmb::NullaryError::Argument_Exceeded2Bytes)});
}

TEST_CASE("Pep/9 driver", "[scope:core][scope:core.langs][kind:int][arch:pep9]") {
  static const auto src = "x: .BLOCK 1\n.BURN 0xFFFF\nSTOP\n.ADDRSS x\n.END\n";
  auto result = assemble<pepp::tc::Pep9DriverOptions>(src);
  for (const auto &[_, diagnostic] : result.diagnostics) UNSCOPED_INFO(diagnostic.message);
  REQUIRE(result.ok());
  const auto machine = std::visit([](const auto &file) { return u16(file->header.e_machine); }, result.elf()->elf);
  CHECK(machine == bits::to_underlying(pepp::bts::ElfMachineType::EM_PEP9));
}
