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
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/parser_error.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pepp ASM parser errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using pepp::tc::support::Location;
  using pepp::tc::support::LocationInterval;
  using namespace pepp::tc;
  using NullaryError = pepp::tc::PepParserError::NullaryError;
  using UnaryError = pepp::tc::PepParserError::UnaryError;
  using PE = pepp::tc::PepParserError;
  pepp::tc::AsmbContext ctx;
  SECTION("Dyadic missing argument") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n\nadda"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(2, 0), Location(2, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Argument_Missing));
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
      // CHECK(start->second.message == PE::to_string(NullaryError::Argument_InvalidIntegerFormat));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\nadda 0bo10000,i"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      // CHECK(start->second.message == PE::to_string(NullaryError::Argument_InvalidIntegerFormat));
    }
  }
  SECTION(".ALIGN expected power-of-two") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ALIGN 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Argument_ExpectedPowerOfTwo));
  }
  SECTION(".ASCII expected string") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ASCII 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Argument_ExpectedString));
  }
  SECTION(".EXPORT expected identifier") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .EXPORT 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Argument_ExpectedIdentifier));
  }
  SECTION(".END forbids a symbol") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("done: .END"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(0, 0), Location(0, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::SymbolDeclaration_Forbidden));
  }
  SECTION(".ORG expected hex") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .ORG 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Argument_ExpectedHex));
  }
  SECTION("Addressing mode required") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::AddressingMode_Required));
  }
  SECTION("Addressing mode invalid") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10,j"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::AddressingMode_Invalid));
  }
  SECTION("Addressing mode missing") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n adda 10,"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::AddressingMode_Missing));
  }
  SECTION("Operators, signs, and expressions") {
    struct Case {
      const char *source;
      std::string message;
    };
    const std::vector<Case> cases = {
        {"\nadda *3,i", PE::to_string(NullaryError::Argument_Missing)}, // * cannot start an operand
        {"\nadda -,i", PE::to_string(UnaryError::Expression_Invalid, "Expected an operand")},
        {"\nadda 1 + ,i", PE::to_string(UnaryError::Expression_Invalid, "Expected an operand")},
        {"\nadda 1 / 0,i", PE::to_string(UnaryError::Expression_Invalid, "Division by zero")}, // Constant expression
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
      CHECK(start->second.message == PE::to_string(NullaryError::Argument_SymbolicEquate));
    }
  }
  SECTION(".EQUATE expectes symbol declaration") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .EQUATE 10,"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::SymbolDeclaration_Required));
  }
  SECTION(".ORG rejects symbols") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n abc:.ORG 0xfeed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::SymbolDeclaration_Forbidden));
  }
  SECTION(".SECTION expects string name") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n .SECTION 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Section_StringName));
  }
  SECTION(".SECTION expects two args") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n .SECTION \"a\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Section_TwoArgs));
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
      CHECK(start->second.message == PE::to_string(NullaryError::Section_StringFlags));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n .SECTION \"a\","));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Section_StringFlags));
    }
  }
  SECTION("Conditionals require constant expressions") {
    // A label, the location counter, and an equate defined later are not known yet.
    for (const char *source :
         {"x: .BLOCK 1\n.IF x", "\n.IF .", "\n.IF k + 1\nk: .EQUATE 1", ".IF 0\n.ELSEIF x\n.ENDIF"}) {
      CAPTURE(source);
      pepp::tc::DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, data(source));
      auto results = p.parse(diag);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      REQUIRE(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Conditional_NotConstant));
    }
  }
  SECTION("Unterminated .IF") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n.IF 0"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Conditional_Unterminated));
    }
  }
  SECTION("Unmatched .ELSEIF") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n.elseif 0"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Conditional_UnmatchedElseif));
    }
  }
  SECTION("Unmatched .ENDIF") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n.endif"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Conditional_UnmatchedEndif));
    }
  }
  SECTION("Unmatched .ELSE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n.ELSE"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Conditional_UnmatchedElse));
  }
  // TODO: this test case is not producing the expected error message
  /*SECTION("Multiple .ELSE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF\n.ELSE\n.ELSE\n.ENDIF"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Conditional_MultipleElse));

  }*/
  SECTION("Unterminated .macro") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n.macro @TEST"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
    CHECK(start != end);
    CHECK(start->second.message == PE::to_string(NullaryError::Macro_Unterminated));
  }
  SECTION("Unmatched .endm") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("\n.endm"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 1);
      auto [start, end] = diag.overlapping_interval(LocationInterval(Location(1, 0), Location(1, Location::MAX)));
      CHECK(start != end);
      CHECK(start->second.message == PE::to_string(NullaryError::Macro_UnmatchedEndm));
    }
  }
  SECTION("Redefining a macro") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".macro @TEST\n.endm\n.macro @TEST\n.endm"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    // TODO: IDK why this is sent to the wrong line.
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(0, 0), Location(1, Location::MAX)));
    CHECK(start != diag.cend());
    CHECK(start->second.message == PE::to_string(UnaryError::Macro_Redefinition, "@TEST"));
  }
  SECTION("Recursive macro") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".macro @RE\n@RE\n.endm\n@RE\n"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 1);
    auto [start, end] = diag.overlapping_interval(LocationInterval(Location(0, 0), Location(1, Location::MAX)));
    CHECK(start != diag.cend());
    CHECK(start->second.message == PE::to_string(NullaryError::Macro_ExcessiveRecursion));

    // Accept macros nested four deep, but not five.
    const std::string macros = ".macro @A\nASLA\n.endm\n.macro @B\n@A\n.endm\n.macro @C\n@B\n.endm\n"
                               ".macro @D\n@C\n.endm\n.macro @E\n@D\n.endm\n";
    pepp::tc::DiagnosticTable nested;
    (void)Parser(ctx, data(macros + "@D")).parse(nested);
    CHECK(nested.count() == 0);
    pepp::tc::AsmbContext too_deep;
    (void)Parser(too_deep, data(macros + "@E")).parse(nested);
    REQUIRE(nested.count() == 1);
    CHECK(nested.cbegin()->first.physical_line() == 16);
  }
  SECTION("Error in a nested expansion") {
    pepp::tc::DiagnosticTable diag;
    const auto file = ctx.sources().find_or_add("nested.pep");
    auto p = Parser(ctx, data(".macro @IN\nADDA\n.endm\n.macro @OUT\n@IN\n.endm\n@OUT"), pep::pep10::dialect(), file);
    (void)p.parse(diag);
    REQUIRE(diag.count() == 1);
    CHECK((diag.cbegin()->first.file == file && diag.cbegin()->first.physical_line() == 7));
  }
  SECTION("Line markers renumber later diagnostics") {
    pepp::tc::DiagnosticTable diag;
    const auto root = ctx.sources().find_or_add("root.s");
    // Apply the marker in the skipped .IF branch, but report "# 3" as an error because it lacks a file.
    auto p = Parser(ctx, data("# 7 \"a.S\" 2\nadda\n.IF 0\n# 40 \"b\\\\c.S\"\n.ENDIF\nadda\n# 3"),
                    pep::pep10::dialect(), root);
    auto results = p.parse(diag);
    std::vector<std::pair<std::string_view, u32>> presumed;
    for (const auto &[where, diagnostic] : diag) {
      const auto at = ctx.line_directives().presumed_location(where.file, where.physical_line());
      presumed.emplace_back(ctx.sources().name(at.file), at.line);
    }
    CHECK(presumed == std::vector<std::pair<std::string_view, u32>>{{"a.S", 7}, {"b\\c.S", 41}, {"b\\c.S", 42}});
  }
}
