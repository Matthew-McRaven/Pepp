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
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb/parser_error.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pepp ASM parser errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using pepp::tc::support::Location;
  using pepp::tc::support::LocationInterval;
  using namespace pepp::tc;
  using NullaryError = pepp::tc::asmb::NullaryError;
  using UnaryError = pepp::tc::asmb::UnaryError;
  using ExprError = pepp::tc::expr::NullaryError;
  pepp::tc::AsmbContext ctx;
  SECTION("Dyadic missing argument") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n\nadda"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(2, 0), Location(2, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Argument_Missing));
    CHECK(start->second.severity == Severity::Fatal);
  }
  SECTION("Invalid integer format") {
    // TODO: would like to recognize invalid integers in lexer but reject them in parser.
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\nadda 0b10000,i"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\nadda 0bo10000,i"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
    }
  }
  SECTION(".ALIGN expected power-of-two") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ALIGN 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Argument_ExpectedPowerOfTwo));
  }
  SECTION(".ASCII expected string") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ASCII 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Argument_ExpectedString));
  }
  SECTION(".EXPORT expected identifier") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .EXPORT 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Argument_ExpectedIdentifier));
  }
  SECTION(".END forbids a symbol") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("done: .END"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(0, 0), Location(0, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::SymbolDeclaration_Forbidden));
  }
  SECTION(".ORG expected hex") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ORG 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Argument_ExpectedHex));
  }
  SECTION("Addressing mode required") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::AddressingMode_Required));
  }
  SECTION("Addressing mode invalid") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10,j"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::AddressingMode_Invalid));
  }
  SECTION("Addressing mode missing") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10,"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::AddressingMode_Missing));
  }
  SECTION("Operators, signs, and expressions") {
    struct Case {
      const char *source;
      std::string message;
    };
    const std::vector<Case> cases = {
        {"\nadda *3,i", to_string(NullaryError::Argument_Missing)}, // * cannot start an operand
        {"\nadda -,i", to_string(UnaryError::Expression_Invalid, to_string(ExprError::Syntax_ExpectedOperand))},
        {"\nadda 1 + ,i", to_string(UnaryError::Expression_Invalid, to_string(ExprError::Syntax_ExpectedOperand))},
        {"\nadda 1 / 0,i", to_string(UnaryError::Expression_Invalid,
                                     to_string(ExprError::Evaluation_DivisionByZero))}, // Constant expression
    };
    for (const auto &c : cases) {
      CAPTURE(c.source);
      pepp::tc::DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, data(c.source));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      REQUIRE(start != end);
      CHECK(start->second.message == c.message);
    }
  }
  SECTION(".EQUATE only references .EQUATEs defined before it") {
    // Equates are assigned values during parsing, eliminating loops, forward references, and labels' unknown addresses.
    for (const char *source : {"\nx: .EQUATE y", "\nx: .EQUATE y + 1", "\nx: .EQUATE 1 - y", "\nx: .EQUATE x + 1",
                               "\nx: .EQUATE y\ny: .EQUATE 1", "l: .BLOCK 1\nx: .EQUATE l + 1"}) {
      CAPTURE(source);
      pepp::tc::DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, data(source));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      REQUIRE(start != end);
      CHECK(start->second.message == to_string(NullaryError::Argument_SymbolicEquate));
    }
  }
  SECTION(".EQUATE expectes symbol declaration") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .EQUATE 10,"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::SymbolDeclaration_Required));
  }
  SECTION(".ORG rejects symbols") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n abc:.ORG 0xfeed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::SymbolDeclaration_Forbidden));
  }
  SECTION(".SECTION expects string name") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .SECTION 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == to_string(NullaryError::Section_StringName));
  }
  SECTION(".SECTION expects two args") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n .SECTION \"a\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == to_string(NullaryError::Section_TwoArgs));
    }
  }
  SECTION(".SECTION expects string flags") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n .SECTION \"a\",10"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == to_string(NullaryError::Section_StringFlags));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n .SECTION \"a\","));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == to_string(NullaryError::Section_StringFlags));
    }
  }
  SECTION("Line markers renumber later diagnostics") {
    pepp::tc::DiagnosticTable diag;
    const auto root = ctx.sources().find_or_add("root.s");
    // Apply the marker in the skipped .IF branch, but report "# 3" as an error because it lacks a file.
    auto p = Parser(ctx, data("# 7 \"a.S\" 2\nadda\n.IF 0\n# 40 \"b\\\\c.S\"\n.ENDIF\nadda\n# 3"),
                    pep::pep10::dialect(), root);
    auto results = p.parse(diag);
    CHECK(diag.count(Severity::Fatal) == 3);
    std::vector<std::pair<std::string_view, u32>> presumed;
    for (const auto &[where, diagnostic] : diag) {
      const auto at = ctx.line_directives().presumed_location(where.file, where.physical_line());
      presumed.emplace_back(ctx.sources().name(at.file), at.line);
    }
    CHECK(presumed == std::vector<std::pair<std::string_view, u32>>{{"a.S", 7}, {"b\\c.S", 41}, {"b\\c.S", 42}});
  }
}
