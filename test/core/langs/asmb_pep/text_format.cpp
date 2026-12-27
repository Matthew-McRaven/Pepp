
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

#include "core/langs/asmb_pep/text_format.hpp"
#include <catch.hpp>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/isa/pep10.hpp"
#include <fmt/format.h>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/driver/executable.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "spdlog/spdlog.h"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };

// The listing of a Pep/10 `source`, which must assemble without errors.
std::vector<std::string> listing_of(std::string source) {
  pepp::tc::ExecutableSpec spec;
  const pepp::tc::FormattingConfig formatting{.listings = {pepp::tc::ListingKind::Assembler}};
  spec.sources.push_back(
      pepp::tc::AssemblySource{"listing.pep", pepp::tc::Pep10DriverConfig{}, formatting, std::move(source)});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  auto result = pepp::tc::assemble_and_link(std::move(spec));
  REQUIRE(result.ok());
  auto listing = result.listing(0);
  REQUIRE(listing.has_value());
  return std::move(*listing);
}
} // namespace

TEST_CASE("Pepp ASM source formatting", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using pepp::tc::format_source;
  pepp::tc::AsmbContext ctx;
  SECTION("a line formats to its canonical spelling") {
    // Source on the left, the text it must format to on the right.
    using T = std::tuple<std::string, std::string>;
    auto [input, expected] = GENERATE(
        as<T>{}, std::make_tuple("\n", ""), std::make_tuple("    ;******* STRO", ";******* STRO"),
        std::make_tuple("NOTA ;hi", "         NOTA                ;hi"),
        std::make_tuple("this: NOTA ;hi", "this:    NOTA                ;hi"),
        std::make_tuple("ADDA 15,d ;hi", "         ADDA    15,d        ;hi"),
        std::make_tuple("this:ADDA this,sfx", "this:    ADDA    this,sfx"),
        // Fix capitalization on addressing modes and mnemonics.
        std::make_tuple("this:addA this,sFx", "this:    ADDA    this,sfx"),
        // Elide addressing mode if it is the default.
        std::make_tuple("br this,I", "         BR      this"), std::make_tuple("br this,x", "         BR      this,x"),
        std::make_tuple("execErr:   .ALIGN     8  ", "execErr: .ALIGN  8"),
        std::make_tuple(R"(execErr:   .ascii "Main failed with return value \0"  )",
                        R"(execErr: .ASCII  "Main failed with return value \0")"),
        // Escape the delimiting quote and leave the other quote raw.
        std::make_tuple(R"(.ascii "say \"hi\" it's \\")", R"(         .ASCII  "say \"hi\" it's \\")"),
        std::make_tuple(R"(LDBA '\'',i)", R"(         LDBA    '\'',i)"),
        std::make_tuple("execErr:   .BLOCK     8  ", "execErr: .BLOCK  8"),
        std::make_tuple("execErr:   .EQUATE     8  ", "execErr: .EQUATE 8"),
        std::make_tuple(R"(.SECTION "text",    "rx")", R"(         .SECTION "text", "rx")"),
        std::make_tuple(".export     feed  ", "         .EXPORT feed"),
        std::make_tuple(".end ;done", "         .END                ;done"),
        std::make_tuple(".ORG     0xfeed  ", "         .ORG    0xFEED"));
    CAPTURE(input);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(input));
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(r.size() == 1);
    CHECK(format_source(pep::pep10::dialect(), r[0]) == expected);
  }
  SECTION("row_of returns the expected instruction and formats as expected") {
    using pepp::tc::PepInstructionLine, pepp::tc::PepInstruction, pepp::tc::SymbolReference;
    const auto *ldwa = pep::row_of(pep::pep10::instructions, "LDWA");
    const auto *br = pep::row_of(pep::pep10::instructions, "BR");
    const auto reference_to = [&](std::string_view name, i64 addend) {
      const auto *entry = ctx.symbol_table()->reference(name).get();
      return SymbolReference{.target = {.symbol = entry, .addend = addend}, .size = 2};
    };
    const auto *with_offset = ctx.make_line<PepInstructionLine>(
        PepInstruction{.row = ldwa, .mode = pep::AddrMode::S, .operand = reference_to(".L3", 2)});
    CHECK(format_source(pep::pep10::dialect(), with_offset) == "         LDWA    .L3+2,s");
    const auto *elided = ctx.make_line<PepInstructionLine>(
        PepInstruction{.row = br, .mode = pep::AddrMode::I, .operand = reference_to("x", 0)});
    CHECK(format_source(pep::pep10::dialect(), elided) == "         BR      x");
  }
  SECTION("Macro Definition") {
    // Bodies are not formatted; they are reproduced as written.
    static const auto txt =
        R"(.MACRO my_macro arg1, arg2
.BYTE 0
.ENDM
)";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(txt));
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    for (const auto &d : diag) SPDLOG_WARN(" {}", d.second.message);
    CHECK(r.size() == 1);
    auto source = format_source(pep::pep10::dialect(), r[0]);

    CHECK(source ==
          R"(         .MACRO my_macro arg1, arg2
.BYTE 0
         .ENDM)");
  }
  SECTION("Macro Instance") {
    static const auto txt = R"(execErr:   my_macro  ;comment)";
    pepp::tc::DiagnosticTable diag;
    const auto mr = ctx.macros();
    auto md = std::make_shared<pepp::tc::MacroDefinition>();
    md->name = "my_macro";
    md->body = "";
    CHECK(mr->insert(md));
    auto p = Parser(ctx, data(txt));
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    CHECK(r.size() == 1);
    auto source = format_source(pep::pep10::dialect(), r[0]);
    CHECK(source == R"(execErr: my_macro             ;comment)");
  }
}

TEST_CASE("Pepp ASM listing formatting",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using namespace pepp::tc::lex;
  using pepp::tc::format_source;
  SECTION("Comment-only") {
    const auto listing = listing_of(R"(;******* STRO)");
    CHECK(listing.size() == 1);
    CHECK(listing[0] == "             ;******* STRO");
  }
  SECTION("Monadic and Dyadic Instructions") {
    // Shows that addresses aren't always 0!
    const auto listing = listing_of(R"(this: NOTA ;hi
ADDA 15,d ;hi)");
    CHECK(listing.size() == 2);
    CHECK(listing[0] == "0000  1E     this:    NOTA                ;hi");
    CHECK(listing[1] == "0001  51000F          ADDA    15,d        ;hi");
  }
  SECTION(".BLOCK") {
    const auto listing = listing_of(R"(execErr:   .BLOCK     7  )");
    CHECK(listing.size() == 3);
    CHECK(listing[0] == "0000  000000 execErr: .BLOCK  7");
    CHECK(listing[1] == "      000000");
    CHECK(listing[2] == "      00");
  }
  SECTION(".END") {
    const auto assemble = [](std::string txt) {
      pepp::tc::DiagnosticTable diag;
      // The lines and tables point into the context, so the caller keeps it.
      auto context = std::make_unique<pepp::tc::AsmbContext>();
      auto &ctx = *context;
      auto p = Parser(ctx, data(txt));
      auto r = p.parse(diag);
      auto code = pepp::tc::parser::flatten_macros(ctx, r);
      auto result = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
      auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
      auto object_code = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir, *ctx.symbol_table());
      CHECK(diag.count() == 0);
      return std::make_tuple(std::move(context), std::move(r), std::move(addresses), std::move(object_code));
    };
    auto [with_ctx, with_r, with_addresses, with_oc] = assemble("LDWA 5,i\nRET\n.END ;done");
    auto [without_ctx, without_r, without_addresses, without_oc] = assemble("LDWA 5,i\nRET");
    const auto bytes = [](const auto &oc) {
      auto span = oc.object_code->get(0, oc.object_code->size());
      return std::vector<u8>(span.begin(), span.end());
    };
    CHECK(bytes(with_oc) == bytes(without_oc));
    REQUIRE(with_r.size() == 3);
    const auto listing = listing_of("LDWA 5,i\nRET\n.END ;done");
    REQUIRE(listing.size() == 3);
    CHECK(listing[2] == "                      .END                ;done");
  }
}

TEST_CASE("Pepp ASM symbol-only line formatting",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  pepp::tc::AsmbContext ctx;
  // Symbol-only lines (with and without a comment) before code with a trailing label.
  static const auto txt = "a: ;hi\nb:\nLDWA 10,d\nend:";
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(txt));
  auto r = p.parse(diag);
  CHECK(diag.count() == 0);
  REQUIRE(r.size() == 4);

  const auto source = pepp::tc::format_source(pep::pep10::dialect(), r);
  const std::vector<std::string> expected_source = {"a:" + std::string(27, ' ') + ";hi", "b:", "         LDWA    10,d",
                                                    "end:"};
  CHECK(source == expected_source);

  const auto bare = [](u16 address, const std::string &text) { return fmt::format("{:04X}{:9}{}", address, "", text); };
  const std::vector<std::string> expected_listing = {bare(0, expected_source[0]), bare(0, expected_source[1]),
                                                     "0000  C1000A " + expected_source[2], bare(3, expected_source[3])};
  CHECK(listing_of(txt) == expected_listing);
}

TEST_CASE("Pepp ASM symbol + value operands", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  // Expressions naming labels need relocations, which are not supported yet; constants are.
  static const auto txt = "ADDA 0x0F + 1,i\n"   // 0x0000, hex + decimal
                          "BR end\n"            // 0x0003, plain symbol operands still work
                          "val: .EQUATE 10 + 5\n"
                          "LDWA val+1,i\n"      // 0x0006, constant symbol + value
                          "end: NOTA";           // 0x0009
  // Expressions format with spaces around the operator, and each row shows the bytes that were generated.
  const auto row = [](u16 address, const char *bytes, const char *source) {
    return fmt::format("{:04X}  {:<6} {}", address, bytes, source);
  };
  const std::vector<std::string> expected = {
      row(0x0, "500010", "         ADDA    0xF + 1,i"),
      row(0x3, "240009", "         BR      end"),
      fmt::format("{:13}{}", "", "val:     .EQUATE 10 + 5"), // Generates no bytes and has no address.
      row(0x6, "C00010", "         LDWA    val + 1,i"),
      row(0x9, "1E", "end:     NOTA"),
  };
  CHECK(listing_of(txt) == expected);
}

TEST_CASE("Pepp ASM object code as pepo", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::format_object_code;
  const std::vector<u8> short_program{0xC0, 0x00, 0x00, 0xE1, 0x00, 0x00};
  std::vector<u8> seventeen(17);
  for (size_t it = 0; it < seventeen.size(); ++it) seventeen[it] = static_cast<u8>(it);
  const auto sixteen = bits::span<const u8>(seventeen).first(16);

  CHECK(format_object_code(short_program) == "C0 00 00 E1 00 00 zz");
  CHECK(format_object_code(seventeen) == "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\n10 zz");
  // zz starts a new line when the last line is full.
  CHECK(format_object_code(sixteen) == "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\nzz");
  CHECK(format_object_code(short_program, 16, false) == "C0 00 00 E1 00 00");
  CHECK(format_object_code({}) == "zz");
  CHECK(format_object_code({}, 16, false).empty());
}
