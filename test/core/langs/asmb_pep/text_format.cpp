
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
#include <fmt/format.h>
#include "core/compile/lex/buffer.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/langs/asmb/asmb_tokens.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/driver/executable.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "spdlog/spdlog.h"

namespace {
static auto data = [](std::string str) { return pepp::tc::support::SeekableData{std::move(str)}; };

// The listing of a Pep/10 `source`, which must assemble without errors.
std::vector<std::string> listing_of(std::string source) {
  pepp::tc::ExecutableSpec spec;
  const pepp::tc::FormattingConfig formatting{.listings = {pepp::tc::ListingKind::Assembler}};
  spec.sources.push_back({"listing.pep", pepp::tc::Pep10DriverConfig{}, formatting, std::move(source)});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep10_user_script()}});
  auto result = pepp::tc::assemble_and_link(std::move(spec));
  REQUIRE(result.ok());
  auto listing = result.listing(0);
  REQUIRE(listing.has_value());
  return std::move(*listing);
}
} // namespace

TEST_CASE("Pepp ASM source formatting", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  using pepp::tc::format_source;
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
        std::make_tuple("execErr:   .BLOCK     8  ", "execErr: .BLOCK  8"),
        std::make_tuple("execErr:   .EQUATE     8  ", "execErr: .EQUATE 8"),
        std::make_tuple(R"(.SECTION "text",    "rx")", R"(         .SECTION "text", "rx")"),
        std::make_tuple(".export     feed  ", "         .EXPORT feed"),
        std::make_tuple(".end ;done", "         .END                ;done"),
        std::make_tuple(".ORG     0xfeed  ", "         .ORG    0xFEED"));
    CAPTURE(input);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(input), std::make_shared<MR>());
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(r.size() == 1);
    CHECK(format_source(pep::pep10::dialect(), r[0].get()) == expected);
  }
  SECTION("Macro Definition") {
    // Bodies are not formatted; they are reproduced as written.
    static const auto txt =
        R"(.MACRO my_macro arg1, arg2
.BYTE 0
.ENDM
)";
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(data(txt), std::make_shared<MR>());
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    for (const auto &d : diag) SPDLOG_WARN(" {}", d.second.message);
    CHECK(r.size() == 1);
    auto source = format_source(pep::pep10::dialect(), r[0].get());

    CHECK(source ==
          R"(         .MACRO my_macro arg1, arg2
.BYTE 0
         .ENDM)");
  }
  SECTION("Macro Instance") {
    static const auto txt = R"(execErr:   my_macro  ;comment)";
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto md = std::make_shared<pepp::tc::MacroDefinition>();
    md->name = "my_macro";
    md->body = "";
    CHECK(mr->insert(md));
    auto p = Parser(data(txt), mr);
    auto r = p.parse(diag);
    CHECK(diag.count() == 0);
    CHECK(r.size() == 1);
    auto source = format_source(pep::pep10::dialect(), r[0].get());
    CHECK(source == R"(execErr: my_macro             ;comment)");
  }
}

TEST_CASE("Pepp ASM listing formatting",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Buffer = pepp::tc::lex::Buffer;
  using Checkpoint = pepp::tc::lex::Checkpoint;
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  using namespace pepp::tc::lex;
  using pepp::tc::format_source;
  SECTION("Comment-only") {
    const auto listing = listing_of(R"(;******* STRO)");
    CHECK(listing.size() == 1);
    CHECK(listing[0] == "            ;******* STRO");
  }
  SECTION("Monadic and Dyadic Instructions") {
    // Shows that addresses aren't always 0!
    const auto listing = listing_of(R"(this: NOTA ;hi
ADDA 15,d ;hi)");
    CHECK(listing.size() == 2);
    CHECK(listing[0] == "0000 1E     this:    NOTA                ;hi");
    CHECK(listing[1] == "0001 51000F          ADDA    15,d        ;hi");
  }
  SECTION(".BLOCK") {
    const auto listing = listing_of(R"(execErr:   .BLOCK     7  )");
    CHECK(listing.size() == 3);
    CHECK(listing[0] == "0000 000000 execErr: .BLOCK  7");
    CHECK(listing[1] == "     000000");
    CHECK(listing[2] == "     00");
  }
  SECTION(".END") {
    const auto assemble = [](std::string txt) {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(data(txt), std::make_shared<MR>());
      auto r = p.parse(diag);
      auto code = pepp::tc::parser::flatten_macros(r);
      auto result = pepp::tc::pepp_split_to_sections(diag, code);
      auto addresses = pepp::tc::pepp_assign_addresses(diag, result.grouped_ir);
      auto object_code = pepp::tc::pepp_to_object_code(diag, addresses, result.grouped_ir);
      CHECK(diag.count() == 0);
      return std::make_tuple(std::move(r), std::move(addresses), std::move(object_code));
    };
    auto [with_r, with_addresses, with_oc] = assemble("LDWA 5,i\nRET\n.END ;done");
    auto [without_r, without_addresses, without_oc] = assemble("LDWA 5,i\nRET");
    const auto bytes = [](const auto &oc) {
      auto span = oc.object_code->get(0, oc.object_code->size());
      return std::vector<u8>(span.begin(), span.end());
    };
    CHECK(bytes(with_oc) == bytes(without_oc));
    REQUIRE(with_r.size() == 3);
    const auto listing = listing_of("LDWA 5,i\nRET\n.END ;done");
    REQUIRE(listing.size() == 3);
    CHECK(listing[2] == "                     .END                ;done");
  }
}

TEST_CASE("Pepp ASM symbol-only line formatting",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using MR = pepp::tc::MacroRegistry;
  // Symbol-only lines (with and without a comment) before code with a trailing label.
  static const auto txt = "a: ;hi\nb:\nLDWA 10,d\nend:";
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(data(txt), std::make_shared<MR>());
  auto r = p.parse(diag);
  CHECK(diag.count() == 0);
  REQUIRE(r.size() == 4);

  const auto source = pepp::tc::format_source(pep::pep10::dialect(), r);
  const std::vector<std::string> expected_source = {"a:" + std::string(27, ' ') + ";hi", "b:", "         LDWA    10,d",
                                                    "end:"};
  CHECK(source == expected_source);

  const auto bare = [](u16 address, const std::string &text) { return fmt::format("{:04X}{:8}{}", address, "", text); };
  const std::vector<std::string> expected_listing = {bare(0, expected_source[0]), bare(0, expected_source[1]),
                                                     "0000 C1000A " + expected_source[2], bare(3, expected_source[3])};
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
    return fmt::format("{:04X} {:<6} {}", address, bytes, source);
  };
  const std::vector<std::string> expected = {
      row(0x0, "500010", "         ADDA    0xF + 1,i"),
      row(0x3, "240009", "         BR      end"),
      fmt::format("{:12}{}", "", "val:     .EQUATE 10 + 5"), // Generates no bytes and has no address.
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

TEST_CASE("Pepp hex and binary listing rows", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::format_bin_rows, pepp::tc::format_hex_rows;
  using Rows = std::vector<std::string>;
  const std::vector<u8> ldba{0xD1, 0x00, 0x0F}, ascii{0x48, 0x69}, five{0x01, 0x02, 0x03, 0x04, 0x05};

  // Rows from CS6E figure 4.20.
  CHECK(format_hex_rows(0x0000, ldba, "Load byte accumulator 'H'") ==
        Rows{"0000     D1000F ;Load byte accumulator 'H'"});
  CHECK(format_hex_rows(0x0010, ascii, "ASCII \"Hi\" characters") ==
        Rows{"0010     4869   ;ASCII \"Hi\" characters"});
  CHECK(format_hex_rows(0x0006, std::vector<u8>{0x00}, "") == Rows{"0006     00"});
  // A blank line has neither address nor object code.
  CHECK(format_hex_rows(std::nullopt, {}, "") == Rows{""});
  // Continuation rows keep their padding.
  CHECK(format_hex_rows(0x0000, five, "five") == Rows{"0000     010203 ;five", "         0405  "});

  CHECK(format_bin_rows(0x0000, ldba) == Rows{"0000     1101 0001 0000 0000 0000 1111"});
  CHECK(format_bin_rows(0x0013, ascii) == Rows{"0013     0100 1000 0110 1001"});
  CHECK(format_bin_rows(0x0000, five) ==
        Rows{"0000     0000 0001 0000 0010 0000 0011", "         0000 0100 0000 0101       "});
}
