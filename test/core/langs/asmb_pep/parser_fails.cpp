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

#include "asmb_parser.hpp"
#include "core/langs/asmb/parse/parser_error.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/expr/error.hpp"

namespace {
using asmb_test::data;
using asmb_test::parse_errors;
} // namespace

TEST_CASE("Pepp ASM parser errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  using namespace pepp::tc;
  using NullaryError = pepp::tc::asmb::NullaryError;
  using UnaryError = pepp::tc::asmb::UnaryError;
  using ExprError = pepp::tc::expr::NullaryError;
  pepp::tc::asmb::Context ctx;
  SECTION("One error on the second line") {
    const auto [source, message] = GENERATE(table<const char *, std::string>({
        {"\nadda", to_string(NullaryError::Operand_Missing)},
        // TODO: would like to recognize invalid integers in lexer but reject them in parser.
        {"\nadda 0b10000,i", to_string(NullaryError::AddressingMode_Required)},
        {"\nadda 0bo10000,i", to_string(NullaryError::AddressingMode_Required)},
        {"\n .ALIGN 3", to_string(NullaryError::Argument_ExpectedPowerOfTwo)},
        {"\n .ALIGN 0", to_string(NullaryError::Argument_ExpectedPowerOfTwo)},
        {"\n .ALIGN 0x10000", to_string(NullaryError::Argument_ExpectedPowerOfTwo)},
        {"\n .ALIGN 0x10002", to_string(NullaryError::Argument_ExpectedPowerOfTwo)},
        {"\n .ASCII 3", to_string(NullaryError::Argument_ExpectedString)},
        {"\n .SKIP 1", to_string(UnaryError::Directive_Invalid, "SKIP")},
        {"\n .EXPORT 3", to_string(NullaryError::Argument_ExpectedIdentifier)},
        {"\ndone: .END", to_string(NullaryError::SymbolDeclaration_Forbidden)},
        {"\n .ORG 3", to_string(NullaryError::Argument_ExpectedHex)},
        {"\n .ORG 0x10005", to_string(NullaryError::Argument_Exceeded2Bytes)},
        {"\n .BLOCK 65537", to_string(NullaryError::Argument_Exceeded2Bytes)},
        {"\n .BLOCK -1", to_string(NullaryError::Argument_Exceeded2Bytes)},
        {"\n abc:.ORG 0xfeed", to_string(NullaryError::SymbolDeclaration_Forbidden)},
        {"\n .SECTION 10", to_string(NullaryError::Section_StringName)},
        {"\n .SECTION \"a\"", to_string(NullaryError::Section_TwoArgs)},
        {"\n .SECTION \"a\",10", to_string(NullaryError::Section_StringFlags)},
        {"\n .SECTION \"a\",", to_string(NullaryError::Section_StringFlags)},
        {"\n .EQUATE 10,", to_string(NullaryError::SymbolDeclaration_Required)},
        {"\nx: .EQUATE -9223372036854775808", to_string(NullaryError::Argument_Exceeded2Bytes)},
        {"\n adda 10", to_string(NullaryError::AddressingMode_Required)},
        {"\n adda 10,j", to_string(NullaryError::AddressingMode_Invalid)},
        {"\n adda 10,", to_string(NullaryError::AddressingMode_Missing)},
        {"\nadda *3,i", to_string(NullaryError::Operand_Missing)}, // * cannot start an operand
        {"\nadda -,i", to_string(UnaryError::Expression_Invalid, to_string(ExprError::Syntax_ExpectedOperand))},
        {"\nadda 1 + ,i", to_string(UnaryError::Expression_Invalid, to_string(ExprError::Syntax_ExpectedOperand))},
        {"\nadda 1 / 0,i", to_string(UnaryError::Expression_Invalid, to_string(ExprError::Evaluation_DivisionByZero))},
    }));
    CAPTURE(source);
    CHECK(parse_errors<Parser>(ctx, source) == std::vector<std::string>{"2: " + message});
  }
  SECTION(".EQUATE only references .EQUATEs defined before it") {
    // Equates are assigned values during parsing, eliminating loops, forward references, and labels' unknown addresses.
    const auto *source = GENERATE("\nx: .EQUATE y", "\nx: .EQUATE y + 1", "\nx: .EQUATE 1 - y", "\nx: .EQUATE x + 1",
                                  "\nx: .EQUATE y\ny: .EQUATE 1", "l: .BLOCK 1\nx: .EQUATE l + 1");
    CAPTURE(source);
    CHECK(parse_errors<Parser>(ctx, source) ==
          std::vector<std::string>{"2: " + to_string(NullaryError::Argument_SymbolicEquate)});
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
