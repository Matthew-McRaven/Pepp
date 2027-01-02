/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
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
#include "core/langs/asmb_pep/parser.hpp"
#include <memory>
#include "asmb_parser.hpp"
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/parse/parser_error.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

// Tests the rules shared by the assemblers, using the Pep/10 parser.
namespace {
using namespace pepp::tc;
using Parser = asmb_pep::Parser;
using asmb::NullaryError;
using asmb::UnaryError;
using asmb_test::parse;
using asmb_test::parse_errors;
using asmb_test::parse_line;

// Returns a character per line (e.g., "clc" for a literal between two conditionals), or '.' for any other line.
std::string kinds_of(std::span<MachineIR *const> lines) {
  std::string ret;
  for (const auto *line : lines)
    if (line->type() == ConditionalDirective::TYPE) ret += 'c';
    else if (line->type() == LiteralDirective::TYPE) ret += 'l';
    else if (line->type() == MacroInstantiation::TYPE) ret += 'm';
    else if (line->type() == CommentLine::TYPE) ret += ';';
    else ret += '.';
  return ret;
}

void define_macro(asmb::Context &ctx, MacroDefinition definition) {
  REQUIRE(ctx.macros().insert(std::make_shared<MacroDefinition>(std::move(definition))));
}

u16 value_of(const asmb::Context &ctx, const MachineIR *line) {
  const auto *literal = dynamic_cast<const LiteralDirective *>(line);
  REQUIRE(literal);
  return value_as<u16>(literal->argument, ctx.symbol_table());
}
} // namespace

TEST_CASE("Assembler directives",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  asmb::Context ctx;
  SECTION("Data") {
    using Which = LiteralDirective::Which;
    const auto [source, which] = GENERATE(table<const char *, Which>({{".ASCII \"hi\"", Which::ASCII},
                                                                      {".ASCII \"\"", Which::ASCII},
                                                                      {".BYTE 255", Which::Byte1},
                                                                      {".BYTE 0", Which::Byte1}}));
    CHECK(parse_line<LiteralDirective, Parser>(ctx, source)->which == which);
  }
  SECTION(".ORG") { CHECK(parse_line<OrgDirective, Parser>(ctx, ".ORG 0xfeed")); }
  SECTION(".SECTION") {
    const auto *text = parse_line<SectionDirective, Parser>(ctx, ".SECTION \".text\", \"rw\"");
    CHECK(text->name == ".text");
    CHECK((text->flags.r && text->flags.w && !text->flags.x));
    const auto *dot = parse_line<SectionDirective, Parser>(ctx, ".SECTION \".\", \"x\"");
    CHECK(dot->name == ".");
    CHECK((!dot->flags.r && !dot->flags.w && dot->flags.x));
  }
  SECTION(".FILE and .LOC") {
    // Later lines assign number 1 to "a.c".
    asmb::Context escape_ctx;
    const auto *file = parse_line<FileDirective, Parser>(escape_ctx, ".FILE 1 \"a\\\\b.c\"");
    CHECK(file->number == 1);
    CHECK(file->operands() == "1 \"a\\\\b.c\"");
    CHECK(!parse_line<FileDirective, Parser>(ctx, ".FILE \"a.c\"")->number);
    const auto lines = parse<Parser>(ctx, ".FILE 1 \"a.c\"\n.LOC 1 22 5");
    REQUIRE(lines.size() == 2);
    const auto *loc = dynamic_cast<const LocDirective *>(lines[1]);
    REQUIRE(loc);
    CHECK(loc->operands() == "1 22 5");

    const auto [source, message] = GENERATE(
        table<const char *, std::string>({{".FILE 0 \"a.c\"", to_string(NullaryError::File_NumberZero)},
                                          {".FILE 1 \"other.c\"", to_string(NullaryError::File_NumberReassigned)},
                                          {".LOC 1", to_string(NullaryError::Argument_ExpectedInteger)},
                                          {".LOC 1 4294967296", to_string(NullaryError::Argument_Exceeded4Bytes)},
                                          {".LOC 1 22 5 is_stmt 1", to_string(NullaryError::Token_MissingNewline)},
                                          {".LOC 2 1", to_string(NullaryError::Loc_UnassignedFile)}}));
    CAPTURE(source);
    CHECK(parse_errors<Parser>(ctx, std::string(".FILE 1 \"a.c\"\n") + source) ==
          std::vector<std::string>{"2: " + message});
  }
  SECTION(".SIZE") {
    const auto *size = parse_line<SizeDirective, Parser>(ctx, ".SIZE f, .-f+1");
    CHECK(size->symbol->name == "f");
    CHECK(to_string(size->size) == ". - f + 1");
    CHECK(parse_errors<Parser>(ctx, ".SIZE 5, 1\n.SIZE f\n.SIZE f,\nf: .SIZE f, 1") ==
          std::vector<std::string>{"1: " + to_string(NullaryError::Argument_ExpectedIdentifier),
                                   "2: " + to_string(NullaryError::Token_MissingComma),
                                   "3: " + to_string(NullaryError::Argument_ExpectedInteger),
                                   "4: " + to_string(NullaryError::SymbolDeclaration_Forbidden)});
  }
}

TEST_CASE("Assembler conditionals",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  asmb::Context ctx;
  SECTION("Skip the lines of untaken branches") {
    const auto [source, kinds] = GENERATE(table<const char *, const char *>({
        {".IF 1\n.BYTE 5\n.ENDIF", "clc"},
        {".IF 0\n.BYTE 5\n.ENDIF", "cc"},
        {"k: .EQUATE 2\n.IF k * 3 == 6\n.BYTE 5\n.ENDIF", ".clc"},
        {".IF 0\n.BYTE 5\n.byte 5\n.ELSEIF 1\n .WORD 1\n.ENDIF", "cclc"},
        {".IF 1\n.BYTE 5\n.ELSEIF 1\n .WORD 1\n.ENDIF", "clcc"},
        {".IF 1\n.BYTE 5\n.ELSEIF 1\n .WORD 1\n.ELSE\n.WORD 5\n.ENDIF", "clccc"},
        // Only evaluate an .ELSEIF if no earlier branch was taken.
        {".IF 1\n.BYTE 5\n.ELSEIF undefined\n.BYTE 6\n.ENDIF", "clcc"},
        {".IF 1\n.IF 1\n.BYTE 5\n.endif\n.ENDIF", "cclcc"},
        {".IF 1\n .IF 0\n .BYTE 5\n .endif\n .ENDIF", "cccc"},
        {".IF 0\n .IF 0\n .BYTE 5\n .ENDIF\n .ENDIF", "cc"},
        // Only a directive starting its line, or following a label, ends a skip.
        {".IF 0\n.BYTE 5 .ENDIF\n.ENDIF", "cc"},
        {".IF 0\n.IF 1\n.BYTE 5\n.ENDIF\n.ENDIF", "cc"},
        {".IF 0\n.IF 1\n.BYTE 5\n.ENDIF\n.ELSE\n.BYTE 6\n.ENDIF", "cclc"},
        {".IF 0\n.align\n.ELSEIF 1\n.IF 0\n.align 2\n.ELSEIF 1\n.word 2\n.endif\n.ENDIF", "cccclcc"},
        {".IF 0\n.align\n.ELSEIF 0\n.ELSE\n.IF 0\n.align 2\n.ELSEIF 0\n.ELSE\n.word 2\n.endif\n.ENDIF", "cccccclcc"},
    }));
    CAPTURE(source);
    CHECK(kinds_of(parse<Parser>(ctx, source)) == kinds);
    CHECK(!ctx.symbol_table().exists("undefined"));
  }
  SECTION("Errors") {
    const auto [source, line, error] = GENERATE(table<const char *, int, NullaryError>({
        {"\n.IF\n.ENDIF", 2, NullaryError::Argument_Missing},
        {"\n.IF 0", 2, NullaryError::Conditional_Unterminated},
        {"\n.IF 1\n\n", 4, NullaryError::Conditional_Unterminated},
        {"\n.elseif 0", 2, NullaryError::Conditional_UnmatchedElseif},
        {"\n.ELSE", 2, NullaryError::Conditional_UnmatchedElse},
        {"\n.endif", 2, NullaryError::Conditional_UnmatchedEndif},
        {".IF 1\n.ELSE\n.ELSE\n.ENDIF", 3, NullaryError::Conditional_MultipleElse},
        // A label, the location counter, and an equate defined later are not known yet.
        {"x: .BLOCK 1\n.IF x\n.BYTE\n.ELSE\n.ENDIF", 2, NullaryError::Conditional_NotConstant},
        {"\n.IF .\n.ENDIF", 2, NullaryError::Conditional_NotConstant},
        {"\n.IF k + 1\n.ENDIF\nk: .EQUATE 1", 2, NullaryError::Conditional_NotConstant},
        {".IF 0\n.ELSEIF x\n.ENDIF", 2, NullaryError::Conditional_NotConstant},
        // The parser still skips the group after the error, so it never reads the invalid .BYTE.
        {".IF 0 5\n.BYTE\n.ENDIF", 1, NullaryError::Token_MissingNewline},
        {".IF 1\n.ELSEIF\n.BYTE\n.ENDIF", 2, NullaryError::Argument_Missing},
        // A labeled conditional still opens or closes its group.
        {"x: .IF 0\n.BYTE\n.ENDIF", 1, NullaryError::SymbolDeclaration_Forbidden},
        {".IF 0\nx: .ENDIF", 2, NullaryError::SymbolDeclaration_Forbidden},
    }));
    CAPTURE(source);
    CHECK(parse_errors<Parser>(ctx, source) ==
          std::vector<std::string>{std::to_string(line) + ": " + to_string(error)});
  }
}

TEST_CASE("Assembler macro definitions",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  asmb::Context ctx;
  SECTION("Register the parameters and body") {
    const auto lines = parse<Parser>(ctx, ".macro @A\n.byte 0xfe\n.endm\n.macro @B feed ; one\n.byte \\feed\n.endm");
    REQUIRE(lines.size() == 2);
    CHECK(dynamic_cast<InlineMacroDefinition *>(lines[0]));
    CHECK(dynamic_cast<InlineMacroDefinition *>(lines[1]));
    const auto nullary = ctx.macros().find("@A"), unary = ctx.macros().find("@B");
    REQUIRE((nullary && unary));
    CHECK((nullary->parameters.empty() && nullary->body == ".byte 0xfe"));
    REQUIRE(unary->parameters.size() == 1);
    CHECK((unary->parameters[0].name == "feed" && unary->body == ".byte \\feed"));
  }
  SECTION("Allow one definition per number of parameters") {
    const std::string macros = ".macro @M a\n.byte \\a\n.endm\n.macro @M a, b\n.word \\b\n.endm\n";
    const auto lines = parse<Parser>(ctx, macros + "@M 1\n@M 2, 3");
    REQUIRE(kinds_of(lines) == "..mm");
    CHECK(static_cast<MacroInstantiation *>(lines[2])->macro->parameters.size() == 1);
    CHECK(static_cast<MacroInstantiation *>(lines[3])->macro->parameters.size() == 2);
    CHECK(parse_errors<Parser>(ctx, "@M 1, 2, 3") ==
          std::vector<std::string>{"1: " + to_string(UnaryError::Macro_WrongArgumentCount, "@M")});
  }
  SECTION("Errors") {
    CHECK(parse_errors<Parser>(ctx, "\n.macro @TEST") ==
          std::vector<std::string>{"2: " + to_string(NullaryError::Macro_Unterminated)});
    CHECK(parse_errors<Parser>(ctx, "\n.endm") ==
          std::vector<std::string>{"2: " + to_string(NullaryError::Macro_UnmatchedEndm)});
    CHECK(parse_errors<Parser>(ctx, ".macro @TEST\n.endm\n.macro @TEST\n.endm\n.byte") ==
          std::vector<std::string>{"3: " + to_string(UnaryError::Macro_Redefinition, "@TEST"),
                                   "5: " + to_string(NullaryError::Argument_ExpectedInteger)});
    // The invalid .BYTE checks that the parser still captures the body after rejecting the label.
    CHECK(parse_errors<Parser>(ctx, "x: .macro @LABELED\n.byte\n.endm") ==
          std::vector<std::string>{"1: " + to_string(NullaryError::SymbolDeclaration_Forbidden)});
  }
}

TEST_CASE("Assembler macro instantiations",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  asmb::Context ctx;
  SECTION("Substitute arguments") {
    define_macro(ctx, {"@NONE", {}, ".byte 15\n"});
    define_macro(ctx, {"@ONE", {{.name = "feed"}}, ".byte \\feed\n"});
    const auto lines = parse<Parser>(ctx, "@NONE\n@ONE 15");
    REQUIRE(kinds_of(lines) == "mm");
    const auto &one = static_cast<MacroInstantiation &>(*lines[1]);
    REQUIRE((one.arguments.size() == 1 && one.lines.size() == 1));
    CHECK(one.arguments[0] == "15");
    CHECK(value_of(ctx, one.lines[0]) == 15);
  }
  SECTION("Count instantiations") {
    // \@ counts the instantiations of all macros, and \+ those of one macro.
    define_macro(ctx, {"@ALL", {}, ".byte \\@"});
    define_macro(ctx, {"@OWN1", {}, ".byte \\+"});
    define_macro(ctx, {"@OWN2", {}, ".byte \\+"});
    const auto lines = asmb::flatten_macros(ctx, parse<Parser>(ctx, "@ALL\n@ALL\n@ALL\n@OWN1\n@OWN2\n@OWN1"));
    std::vector<u16> values;
    for (const auto *line : lines) values.push_back(value_of(ctx, line));
    CHECK(values == std::vector<u16>{0, 1, 2, 0, 0, 1});
  }
  SECTION("Omit expansion comments on request") {
    define_macro(ctx, {"@ON", {}, ".byte 1\n"});
    define_macro(ctx, {"@OFF", {}, ".byte 2\n", false});
    const auto lines = parse<Parser>(ctx, "@ON\n@OFF");
    CHECK(kinds_of(asmb_pep::flatten_macros(ctx, lines, true)) == ";l;l");
    CHECK(kinds_of(asmb_pep::flatten_macros(ctx, lines, false)) == "ll");
    const auto definition = parse<Parser>(ctx, ".macro @CR\r\n.byte 3\r\n.byte 4\r\n.endm\r\n");
    std::vector<std::string_view> rows;
    for (const auto *line : asmb_pep::flatten_macros(ctx, definition, true, true))
      rows.push_back(static_cast<const CommentLine *>(line)->comment.value);
    CHECK(rows == std::vector<std::string_view>{".macro @CR", ".byte 3", ".byte 4", ".endm"});
    CHECK(ctx.macros().find("@CR")->body == ".byte 3\n.byte 4");
  }
  SECTION("Hide conditionals from listings on request") {
    define_macro(ctx, {"@M", {}, ".IF 1\n.BYTE 1\n.ENDIF", true, false});
    // A conditional in a macro body may be nested in the caller's conditional.
    const auto lines = parse<Parser>(ctx, ".IF 1\n@M\n.ENDIF");
    REQUIRE(kinds_of(lines) == "cmc");
    const auto body = static_cast<MacroInstantiation *>(lines[1])->lines;
    REQUIRE(kinds_of(body) == "clc");
    using namespace bits;
    for (const auto *line : body) {
      CAPTURE(line->type());
      CHECK(any(line->line_flags & MachineIR::Flags::HiddenFromListing) ==
            (line->type() == ConditionalDirective::TYPE));
      CHECK(!any(line->line_flags & MachineIR::Flags::HiddenFromSource));
    }
  }
  SECTION("Share a name with an instruction") {
    define_macro(ctx, {"NOTA", {{.name = "x"}}, ".byte \\x\n"});
    // Prefer the instruction when the operands fit it.
    const auto lines = parse<Parser>(ctx, "NOTA\nNOTA 5");
    REQUIRE(kinds_of(lines) == ".m");
    CHECK(dynamic_cast<asmb_pep::InstructionLine *>(lines[0]));
  }
}

TEST_CASE("Assembler macro instantiation errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  asmb::Context ctx;
  SECTION("Share a name with an instruction") {
    // Report the instruction's error if the macro's body is invalid or no ADDA macro takes three arguments.
    define_macro(ctx, {"ADDA", {{.name = "x"}}, ".byte \\x,\n"});
    CHECK(parse_errors<Parser>(ctx, "ADDA 10") ==
          std::vector<std::string>{"1: " + to_string(NullaryError::AddressingMode_Required)});
    CHECK(parse_errors<Parser>(ctx, "ADDA 10,j,k") ==
          std::vector<std::string>{"1: " + to_string(NullaryError::AddressingMode_Invalid)});
  }
  SECTION("Limit the depth of nested expansions") {
    CHECK(parse_errors<Parser>(ctx, ".macro @RE\n@RE\n.endm\n@RE\n") ==
          std::vector<std::string>{"4: " + to_string(NullaryError::Macro_ExcessiveRecursion)});
    // Accept macros nested four deep, but not five.
    const std::string macros = ".macro @A\nASLA\n.endm\n.macro @B\n@A\n.endm\n.macro @C\n@B\n.endm\n"
                               ".macro @D\n@C\n.endm\n.macro @E\n@D\n.endm\n";
    (void)parse<Parser>(ctx, macros + "@D");
    CHECK(parse_errors<Parser>(ctx, "@E") ==
          std::vector<std::string>{"1: " + to_string(NullaryError::Macro_ExcessiveRecursion)});
  }
  SECTION("Confine conditionals to their macro body") {
    CHECK(parse_errors<Parser>(ctx, ".macro @OPEN\n.IF 0\n.endm\n@OPEN\n.BYTE") ==
          std::vector<std::string>{"4: " + to_string(NullaryError::Conditional_Unterminated),
                                   "5: " + to_string(NullaryError::Argument_ExpectedInteger)});
    CHECK(parse_errors<Parser>(ctx, ".macro @CLOSE\n.ENDIF\n.endm\n.IF 1\n@CLOSE\n.ENDIF") ==
          std::vector<std::string>{"5: " + to_string(NullaryError::Conditional_UnmatchedEndif)});
  }
  SECTION("Report an error in a nested expansion at the outermost instantiation") {
    DiagnosticTable diag;
    const auto file = ctx.sources().find_or_add("nested.pep");
    const auto source = asmb_test::data(".macro @IN\nADDA\n.endm\n.macro @OUT\n@IN\n.endm\n@OUT");
    (void)Parser(ctx, support::SeekableData{source}, pep::pep10::dialect(), file).parse(diag);
    REQUIRE(diag.count() == 1);
    CHECK((diag.cbegin()->first.file == file && diag.cbegin()->first.physical_line() == 7));
  }
}

TEST_CASE("Locate an unrecognized token that starts a line",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  asmb::Context ctx;
  DiagnosticTable diag;
  (void)Parser(ctx, asmb_test::data("ASLA\n  , 5")).parse(diag);
  REQUIRE(diag.count() == 1);
  CHECK(diag.cbegin()->first.span.lower() == support::Location{1, 2});
}
