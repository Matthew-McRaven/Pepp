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
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/parse/parser_error.hpp"
#include "core/langs/asmb_riscv/parser.hpp"

namespace {
using asmb_test::parse;
using asmb_test::parse_errors;
using asmb_test::parse_line;
} // namespace

TEST_CASE("RISCV ASM parser", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv][!throws]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("No input") { CHECK(parse_line<EmptyLine, Parser>(ctx, " ")); }
  SECTION("R Type: add x1, x2, x3") {
    const auto *as_r = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "add x1, x2, x3");
    CHECK(as_r->mnemonic == riscv::ADD);
    CHECK(as_r->rd == 1);
    CHECK(as_r->rs1 == 2);
    CHECK(as_r->rs2 == 3);
  }
  SECTION("I Type: lw x1, 0(x3)") {
    const auto *as_i = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "lw x1, 0(x3)");
    CHECK(as_i->mnemonic == riscv::LW);
    CHECK(as_i->rd == 1);
    CHECK(as_i->rs1 == 3);
    CHECK(!is_empty(as_i->imm));
    CHECK(value_as<u32>(as_i->imm, ctx.symbol_table()) == 0);
  }
  SECTION("I Type: addi x1, x7, 0xfeed") {
    const auto *as_i = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "addi x1, x7, 0xfeed");
    CHECK(as_i->mnemonic == riscv::ADDI);
    CHECK(as_i->rd == 1);
    CHECK(as_i->rs1 == 7);
    CHECK(!is_empty(as_i->imm));
    CHECK(value_as<u32>(as_i->imm, ctx.symbol_table()) == 0xfeed);
  }
  SECTION("S Type: sw x1, 0(x3)") {
    const auto *as_s = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "sw x1, 0xfeed(x3)");
    CHECK(as_s->mnemonic == riscv::SW);
    CHECK(as_s->rs2 == 1);
    CHECK(as_s->rs1 == 3);
    CHECK(!is_empty(as_s->imm));
    CHECK(value_as<u32>(as_s->imm, ctx.symbol_table()) == 0xfeed);
  }
  SECTION("An omitted offset is 0: lw x1, (x3)") {
    const auto *as_i = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "lw x1, (x3)");
    CHECK(as_i->mnemonic == riscv::LW);
    CHECK(as_i->rs1 == 3);
    CHECK(value_as<u32>(as_i->imm, ctx.symbol_table()) == 0);
  }
  SECTION("B Type: BEQ x5, x7, 15") {
    const auto *as_b = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "BEQ x5, x7, 15");
    CHECK(as_b->mnemonic == riscv::BEQ);
    CHECK(as_b->rs1 == 5);
    CHECK(as_b->rs2 == 7);
    CHECK(!is_empty(as_b->imm));
    CHECK(value_as<u32>(as_b->imm, ctx.symbol_table()) == 15);
  }
  SECTION("Local labels") {
    const auto results = parse<Parser>(ctx, ".Lloop: addi x1, x1, -1\nbne x1, x0, .Lloop\na.b: beq x0, x0, a.b");
    REQUIRE(results.size() == 3);
    const auto declared = results[0]->typed_attribute<SymbolDeclaration>();
    REQUIRE(declared);
    CHECK(declared->entry->name == ".Lloop");
    const auto branch = dynamic_cast<asmb_riscv::IntegerInstruction *>(results[1]);
    REQUIRE(branch);
    CHECK(to_string(branch->imm) == ".Lloop");
  }
  SECTION("J Type: JaL x31, -72") {
    const auto *as_j = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "JaL x31, -72");
    CHECK(as_j->mnemonic == riscv::JAL);
    CHECK(as_j->rd == 31);
    CHECK(!is_empty(as_j->imm));
    CHECK(value_as<i32>(as_j->imm, ctx.symbol_table()) == -72);
  }
  SECTION("U Type: auipc x31, 0xcafe") {
    const auto *as_u = parse_line<asmb_riscv::IntegerInstruction, Parser>(ctx, "auipc x31, 0xcafe");
    CHECK(as_u->mnemonic == riscv::AUIPC);
    CHECK(as_u->rd == 31);
    CHECK(!is_empty(as_u->imm));
    CHECK(value_as<u32>(as_u->imm, ctx.symbol_table()) == 0xcafe);
  }
  SECTION("Immediates may be expressions") {
    const auto results =
        parse<Parser>(ctx, "addi x1, x2, 4 * 3 + 1\nlw x1, 8 + 4(x3)\naddi x1, x2, -1\nl: jal ra, l + 4\njal l + 4");
    REQUIRE(results.size() == 5);
    const auto imm = [&](size_t index) { return dynamic_cast<asmb_riscv::IntegerInstruction *>(results[index])->imm; };
    CHECK(std::holds_alternative<asmb::Expression>(imm(0)));
    CHECK(value_as<i32>(imm(0), ctx.symbol_table()) == 13);
    CHECK(to_string(imm(0)) == "4 * 3 + 1");
    // An expression ends at the parenthesized register.
    CHECK(value_as<i32>(imm(1), ctx.symbol_table()) == 12);
    CHECK(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[1])->rs1 == 3);
    // A signed decimal is still parsed as before.
    CHECK(std::get<asmb::Immediate>(imm(2)).format == asmb::LiteralFormat::SignedDecimal);
    CHECK(to_string(imm(3)) == "l + 4");
    CHECK(to_string(imm(4)) == "l + 4");
    // A register tried as an immediate does not linger as a symbol.
    CHECK(!ctx.symbol_table().exists("ra"));
    // Registers must not accidentally become symbols.
    CHECK(!ctx.symbol_table().exists("x3"));
    CHECK(!ctx.symbol_table().exists("x1"));
  }
  SECTION("Relocation modifiers") {
    const auto results = parse<Parser>(ctx, "lui x1, %hi(0x12345FFF)\naddi x1, x1, %lo(0x12345FFF)");
    REQUIRE(results.size() == 2);
    // %hi rounds up, since %lo's lower 12 bits are sign-extended: 0x12346000 - 1 == 0x12345FFF.
    CHECK(value_as<u32>(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[0])->imm, ctx.symbol_table()) ==
          0x12346);
    CHECK(value_as<i32>(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[1])->imm, ctx.symbol_table()) == -1);
    // Only the known modifiers may be named with a %.
    CHECK(parse_errors<Parser>(ctx, "addi x1, x1, %nope(1)").size() == 1);
  }
  SECTION("Constant expressions are checked as they are parsed") {
    CHECK(parse_errors<Parser>(ctx, "addi x1, x2, 1 / 0").size() == 1);
  }
  SECTION("Unknown mnemonics and directives, and missing operands") {
    CHECK(parse_errors<Parser>(ctx, "foo x1\nadd x1") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::UnaryError::Token_Invalid, "Identifier(foo)"),
                                   "2: add: " + asmb::to_string(asmb::NullaryError::Operand_ExpectedRS1)});
    CHECK(parse_errors<Parser>(ctx, ".nope") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::UnaryError::Directive_Invalid, "NOPE")});
  }
}

TEST_CASE("RISCV ASM parser directives",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;

  SECTION(".ALIGN") {
    CHECK(parse_line<AlignDirective, Parser>(ctx, ".ALIGN 1")->which == AlignDirective::Which::Pow2);
    CHECK(parse_line<AlignDirective, Parser>(ctx, "s: .ALIGN 3"));
  }

  SECTION(".BALIGN") {
    CHECK(parse_line<AlignDirective, Parser>(ctx, ".BALIGN 1"));
    CHECK(parse_line<AlignDirective, Parser>(ctx, "s: .BALIGN 4"));
  }

  SECTION(".P2ALIGN") {
    CHECK(parse_line<AlignDirective, Parser>(ctx, ".P2ALIGN 1"));
    CHECK(parse_line<AlignDirective, Parser>(ctx, "s: .P2ALIGN 3"));
  }

  SECTION(".ASCIZ") {
    CHECK(parse_line<LiteralDirective, Parser>(ctx, ".ASCIZ \"hi\""));
    CHECK(parse_line<LiteralDirective, Parser>(ctx, ".STRING \"\""));
  }

  SECTION(".BLOCK") {
    CHECK(parse_line<BlockDirective, Parser>(ctx, ".BLOCK 7"));
    CHECK(parse_line<BlockDirective, Parser>(ctx, ".ZERO 7"));
    CHECK(parse_line<BlockDirective, Parser>(ctx, ".skip 7"));
    CHECK(parse_line<BlockDirective, Parser>(ctx, ".space 7"));
  }

  SECTION(".EQUATE") {
    // Equates are as wide as a word.
    const auto results = parse<Parser>(ctx, "s: .EQUATE 10\n"
                                            "w: .EQUATE 0x12345678");
    REQUIRE(results.size() == 2);
    CHECK(dynamic_cast<EquateDirective *>(results[0]));
    CHECK(numeric_value(*ctx.symbol_table().get("s")) == 10);
    CHECK(numeric_value(*ctx.symbol_table().get("w")) == 0x12345678);
  }

  SECTION(".HALF") { CHECK(parse_line<LiteralDirective, Parser>(ctx, ".HALF 0xFFFF")); }

  SECTION("Directives that select a section") {
    {
      const auto *r0 = parse_line<SectionDirective, Parser>(ctx, ".TEXT");
      CHECK(r0->name == ".text");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == true);
      CHECK(r0->flags.z == false);
    }
    {
      const auto *r0 = parse_line<SectionDirective, Parser>(ctx, ".BSS");
      CHECK(r0->name == ".bss");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == true);
    }
    {
      const auto *r0 = parse_line<SectionDirective, Parser>(ctx, ".data");
      CHECK(r0->name == ".data");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == false);
    }
    {
      const auto *r0 = parse_line<SectionDirective, Parser>(ctx, ".rodata");
      CHECK(r0->name == ".rodata");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == false);
    }
  }

  SECTION(".section") {
    const auto flags_of = [&](const char *source) {
      CAPTURE(source);
      const auto flags = parse_line<SectionDirective, Parser>(ctx, source)->flags;
      return (flags.alloc ? "a" : "") + flags.to_string();
    };
    CHECK(flags_of(".section .rodata.str1.4,\"aMS\",@progbits,1") == "ar");
    CHECK(flags_of(".section \"foo-bar.x\" , \"aw\", %nobits # comment") == "arwz");
    CHECK(flags_of(".section .bss.x, \"aw\"") == "arwz");
    CHECK(flags_of(".section .text.hot") == "arx");
    CHECK(flags_of(".section .comment") == "");
    CHECK(flags_of(".section .note.GNU-stack,\"\",@progbits") == "");
    CHECK(parse_line<SectionDirective, Parser>(ctx, ".section foo-bar.x")->name == "foo-bar.x");
    // A name alone selects the section with its first flags.
    const auto lines = parse<Parser>(ctx, ".section .mine, \"aw\"\n.section .mine");
    CHECK(dynamic_cast<SectionDirective *>(lines[1])->flags == dynamic_cast<SectionDirective *>(lines[0])->flags);
  }

  SECTION(".WORD") { CHECK(parse_line<LiteralDirective, Parser>(ctx, ".WORD 0xFEEDBEEF")); }
  SECTION("Data and .EQUATE allow expressions") {
    const auto results = parse<Parser>(
        ctx, ".WORD 1 << 4\n.HALF 0xFF + 1\n.BYTE 'a' + 1\na: .EQUATE 2\nb: .EQUATE a * 3\n.WORD 'a'\n.WORD 1 + 2 & 2\n"
             ".WORD 1 == 1\n.BYTE 1 == 1\n.WORD (a == 2) & 6\nc: .EQUATE 1 == 1");
    REQUIRE(results.size() == 11);
    const auto literal = [&](size_t index) { return dynamic_cast<LiteralDirective *>(results[index])->argument; };
    CHECK(value_as<u32>(literal(0), ctx.symbol_table()) == 16);
    CHECK(value_as<u16>(literal(1), ctx.symbol_table()) == 0x100);
    CHECK(value_as<u8>(literal(2), ctx.symbol_table()) == 'b');
    CHECK(value_as<u32>(literal(5), ctx.symbol_table()) == 'a');
    // GNU as binds & tighter than +.
    CHECK(value_as<u32>(literal(6), ctx.symbol_table()) == 3);
    CHECK(numeric_value(*ctx.symbol_table().get("b")) == 6);
    // In GNU as, a true comparison is -1.
    CHECK(value_as<u32>(literal(7), ctx.symbol_table()) == 0xFFFF'FFFF);
    CHECK(value_as<u8>(literal(8), ctx.symbol_table()) == 0xFF);
    CHECK(value_as<u32>(literal(9), ctx.symbol_table()) == 6);
    CHECK(numeric_value(*ctx.symbol_table().get("c")) == 0xFFFF'FFFF);
  }
  SECTION("Constant-evaluated functions") {
    // %defined takes identifiers, %constant takes arbitrary expressions. k is a constant, l is a defined label without
    // a value, and m is defined after its use.
    for (const auto &[expression, expected] : std::vector<std::pair<std::string, u64>>{
             {"%defined(k)", 1},
             {"%constant(k)", 1},
             {"%defined(l)", 1},
             {"%constant(l)", 0},
             {"%defined(m)", 0},
             {"%defined(never)", 0},
             {"%constant(k + 1)", 1},
             {"%constant(5)", 1},
             {"%constant(l + 1)", 0},
         }) {
      CAPTURE(expression);
      pepp::tc::asmb::Context local_ctx;
      (void)parse<Parser>(local_ctx, "k: .equ 6\nl: .byte 0\nr: .equ " + expression + "\nm:");
      CHECK(numeric_value(*local_ctx.symbol_table().get("r")) == expected);
      // Arguments are not added to the symbol table.
      CHECK(!local_ctx.symbol_table().exists("never"));
    }
    // %bitwidth counts a sign bit only for negative values allowing a range of [-2^(n-1), 2^n) for n bits.
    for (const auto &[expression, expected] : std::vector<std::pair<std::string, u64>>{
             {"%bitwidth(0)", 0},
             {"%bitwidth(5)", 3},
             {"%bitwidth(-1)", 1},
             {"%bitwidth((1 == 1) & 7)", 3},
             {"%bitwidth(-2048)", 12},
             {"%bitwidth(-0x80000000)", 32},
             {"%bitwidth(0xFFFFFFFF)", 32},
             {"%bitwidth(0x100000000)", 33},
         }) {
      CAPTURE(expression);
      pepp::tc::asmb::Context local_ctx;
      (void)parse<Parser>(local_ctx, "r: .equ " + expression);
      CHECK(numeric_value(*local_ctx.symbol_table().get("r")) == expected);
    }
  }
}

TEST_CASE("RISCV ASM parser directive errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*][!throws]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("Expression constraints for assembler directives") {
    // An equate accepts a constant, or a symbol plus a constant.
    CHECK(parse_errors<Parser>(ctx, "l: .WORD 0\n.set b, 2 * l\n.set c d\n.set 5, l\n.set e, f\n.set f, e + 1") ==
          std::vector<std::string>{"2: " + to_string(asmb::NullaryError::Argument_SymbolicEquate),
                                   "3: " + to_string(asmb::NullaryError::Token_MissingComma),
                                   "4: " + to_string(asmb::NullaryError::Argument_ExpectedIdentifier),
                                   "6: " + to_string(asmb::UnaryError::Equate_DefinitionLoop, "f")});
  }
  SECTION(".ERROR only triggers in taken branches") {
    CHECK(parse_errors<Parser>(ctx, ".if 0\n.error \"skipped\"\n.endif\n.if 0x10000\n.error \"user text\"\n.endif") ==
          std::vector<std::string>{"5: user text"});
  }
  SECTION("Alignments must be powers of two up to 2^31") {
    CHECK(parse_errors<Parser>(ctx, ".balign 0\n.balign 3\n.p2align 31\n.p2align 32\n"
                                    ".balign 0x100000001\n.balign 0x100000000\n.p2align 0x100000002") ==
          std::vector<std::string>{"2: " + asmb::to_string(asmb::NullaryError::Alignment_NotPowerOfTwo),
                                   "4: " + asmb::to_string(asmb::NullaryError::Alignment_TooLarge),
                                   "5: " + asmb::to_string(asmb::NullaryError::Alignment_NotPowerOfTwo),
                                   "6: " + asmb::to_string(asmb::NullaryError::Alignment_TooLarge),
                                   "7: " + asmb::to_string(asmb::NullaryError::Alignment_TooLarge)});
  }
  SECTION("A size must fit in an address") {
    CHECK(parse_errors<Parser>(ctx, ".zero 0x100000001") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Argument_Exceeded4Bytes)});
  }
  SECTION(".section") {
    CHECK(parse_errors<Parser>(
              ctx, ".section\n.section .a, \"aG\", @progbits\n.section .a, \"a\", @foo\n.section .tdata.x") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Section_MissingName),
                                   "2: " + asmb::to_string(asmb::UnaryError::Section_UnknownFlag, "\"aG\""),
                                   "3: " + asmb::to_string(asmb::UnaryError::Section_UnknownType, "@foo"),
                                   "4: " + asmb::to_string(asmb::UnaryError::Section_ThreadLocal, ".tdata.x")});
  }
  SECTION(".option") {
    CHECK(parse_errors<Parser>(ctx, ".option push\n.option rvc\n.option arch, +m\n.option pop") ==
          std::vector<std::string>{"2: " + asmb::to_string(asmb::UnaryError::Option_Unsupported, "rvc"),
                                   "3: " + asmb::to_string(asmb::UnaryError::Option_Unsupported, "arch, +m")});
  }
  SECTION(".attribute") {
    CHECK(parse_errors<Parser>(ctx, ".attribute foo, 1\n.attribute arch \"rv32i\"\n.attribute arch, 1\n"
                                    ".attribute stack_align, \"16\"\n.attribute arch, \"rv32i9p0\"\n"
                                    ".attribute Tag_RISCV_stack_align, 16\n.attribute 41, \"text\"") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::UnaryError::Attribute_UnknownName, "foo"),
                                   "2: " + asmb::to_string(asmb::NullaryError::Token_MissingComma),
                                   "3: " + asmb::to_string(asmb::NullaryError::Argument_ExpectedString),
                                   "4: " + asmb::to_string(asmb::NullaryError::Argument_ExpectedInteger),
                                   "5: " + asmb::to_string(asmb::UnaryError::Attribute_InvalidArch,
                                                           "unsupported version number 9.0 for extension 'i'")});
  }
  SECTION("Symbol directives") {
    CHECK(parse_errors<Parser>(ctx, ".type f\n.type f, @bogus\n.type f, @object, 1\nfoo: .globl foo") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Token_MissingComma),
                                   "2: " + asmb::to_string(asmb::UnaryError::Symbol_UnknownType, "@bogus"),
                                   "3: " + asmb::to_string(asmb::UnaryError::Symbol_UnknownType, ""),
                                   "4: " + asmb::to_string(asmb::NullaryError::SymbolDeclaration_Forbidden)});
  }
  SECTION(".ENDM requires a .MACRO") {
    CHECK(parse_errors<Parser>(ctx, ".endm") ==
          std::vector<std::string>{"1: " + asmb::to_string(asmb::NullaryError::Macro_UnmatchedEndm)});
  }
}

TEST_CASE("RISCV ASM parser symbol-only lines",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  // Symbol-only lines (with and without comments) interleaved with other line types.
  const auto results = parse<Parser>(ctx, "a: # first\n"
                                          "b:\n"
                                          "# note\n"
                                          "\n"
                                          "c: add x1, x2, x3\n"
                                          "d:\n"
                                          ".WORD 0xFEEDBEEF\n"
                                          "e:");
  REQUIRE(results.size() == 8);
  const auto symbol_line = [&](size_t index, const char *name) {
    auto line = dynamic_cast<SymbolLine *>(results[index]);
    REQUIRE(line);
    CHECK(line->symbol.entry->name == name);
    return line;
  };
  CHECK(symbol_line(0, "a")->typed_attribute<Comment>());
  CHECK(!symbol_line(1, "b")->typed_attribute<Comment>());
  CHECK(dynamic_cast<CommentLine *>(results[2]));
  CHECK(dynamic_cast<EmptyLine *>(results[3]));
  REQUIRE(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[4]));
  CHECK(results[4]->typed_attribute<SymbolDeclaration>()->entry->name == "c");
  symbol_line(5, "d");
  REQUIRE(dynamic_cast<LiteralDirective *>(results[6]));
  // A symbol-only line's symbol does not belong to the following line.
  CHECK(!results[6]->typed_attribute<SymbolDeclaration>());
  symbol_line(7, "e");
}

TEST_CASE("RISCV ASM pseudo-instructions",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("Multi-instruction pseudo-instructions expand as macros") {
    const auto results = parse<Parser>(ctx, "sext.b x1, x2");
    REQUIRE(results.size() == 1);
    const auto macro = dynamic_cast<MacroInstantiation *>(results[0]);
    REQUIRE(macro);
    REQUIRE(macro->lines.size() >= 2);
    const auto slli = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[0]);
    const auto srai = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[1]);
    REQUIRE(slli);
    REQUIRE(srai);
    CHECK(slli->mnemonic == riscv::SLLI);
    CHECK((slli->rd == 1 && slli->rs1 == 2 && value_as<u32>(slli->imm, ctx.symbol_table()) == 24));
    CHECK(srai->mnemonic == riscv::SRAI);
    CHECK((srai->rd == 1 && srai->rs1 == 1 && value_as<u32>(srai->imm, ctx.symbol_table()) == 24));
  }
  SECTION("Global loads/stores") {
    const auto results = parse<Parser>(ctx, "lw x5, msg\nsw x5, msg, x6\nlw x5, 0(x6)\nsw x5, 0(x6)");
    REQUIRE(results.size() == 4);
    const auto lines = [&](int index) {
      const auto macro = dynamic_cast<MacroInstantiation *>(results[index]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 2);
      const auto auipc = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[0]);
      REQUIRE(auipc);
      CHECK(to_string(auipc->imm) == "%pcrel_hi(msg)");
      return std::pair{auipc, macro->lines[1]};
    };
    // A load's auipc writes its rd, while a store's writes the scratch rt.
    const auto [load_auipc, load_line] = lines(0);
    const auto lw = dynamic_cast<asmb_riscv::IntegerInstruction *>(load_line);
    REQUIRE(lw);
    CHECK((load_auipc->rd == 5 && lw->rd == 5 && lw->rs1 == 5 && to_string(lw->imm) == "%pcrel_lo(.Lpcrel_hi0)"));
    const auto [store_auipc, store_line] = lines(1);
    const auto sw = dynamic_cast<asmb_riscv::IntegerInstruction *>(store_line);
    REQUIRE(sw);
    CHECK((store_auipc->rd == 6 && sw->rs2 == 5 && sw->rs1 == 6 && to_string(sw->imm) == "%pcrel_lo(.Lpcrel_hi1)"));
    // Prefers matching the instruction alternative when possible.
    CHECK(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[2]));
    CHECK(dynamic_cast<asmb_riscv::IntegerInstruction *>(results[3]));
  }
  SECTION("Pseudo-instructions are case-insensitive, like instructions") {
    for (const char *source : {"LI x5, 1", "SEXT.B x1, x2", "Lw x5, msg"}) {
      CAPTURE(source);
      pepp::tc::asmb::Context local_ctx;
      CHECK(parse_line<MacroInstantiation, Parser>(local_ctx, source));
    }
  }
  SECTION("Load immediate") {
    // The (instruction) lines of the macro instantiation for li.
    pepp::tc::asmb::Context local_ctx;
    const auto expand = [&](const char *source) {
      const auto results = parse<Parser>(local_ctx, source);
      const auto macro = dynamic_cast<MacroInstantiation *>(results.back());
      REQUIRE(macro);
      std::vector<asmb_riscv::IntegerInstruction *> ret;
      for (const auto &line : macro->lines)
        if (auto instruction = dynamic_cast<asmb_riscv::IntegerInstruction *>(line)) ret.push_back(instruction);
      return ret;
    };

    // imm fits in low-12 bits
    for (const auto &[source, imm] :
         {std::pair{"li x5, 5", 5}, std::pair{"li x5, -2048", -2048}, std::pair{"li x5, 0xFFFFFFFF", -1}}) {
      CAPTURE(source);
      const auto lines = expand(source);
      REQUIRE(lines.size() == 1);
      CHECK(lines[0]->mnemonic == riscv::ADDI);
      CHECK((lines[0]->rd == 5 && lines[0]->rs1 == 0 && value_as<i32>(lines[0]->imm, local_ctx.symbol_table()) == imm));
    }
    // imm fits in only hi-20
    const auto upper = expand("li x5, 0x10000");
    REQUIRE(upper.size() == 1);
    CHECK(upper[0]->mnemonic == riscv::LUI);
    CHECK((upper[0]->rd == 5 && value_as<u32>(upper[0]->imm, local_ctx.symbol_table()) == 0x10));

    // Otherwise a lui+addi pair
    const auto pair = expand("k: .equ 0x7FF\nli x5, k + 1");
    REQUIRE(pair.size() == 2);
    CHECK(pair[0]->mnemonic == riscv::LUI);
    CHECK((pair[0]->rd == 5 && value_as<u32>(pair[0]->imm, local_ctx.symbol_table()) == 1));
    CHECK(pair[1]->mnemonic == riscv::ADDI);
    CHECK((pair[1]->rd == 5 && pair[1]->rs1 == 5 && value_as<i32>(pair[1]->imm, local_ctx.symbol_table()) == -2048));
  }
  SECTION("Flattened expansions have updated source intervals") {
    const auto flattened = asmb::flatten_macros(ctx, parse<Parser>(ctx, "add x1, x2, x3\nli x5, 0x12345678"));
    // li needs to be lui+addi
    REQUIRE(flattened.size() >= 3);
    CHECK(flattened[0]->location.span.lower().row == 0);
    // Both lui+addi are treated as being on line 1.
    for (size_t it = 1; it < flattened.size(); ++it) CHECK(flattened[it]->location.span.lower().row == 1);
  }
  SECTION("Load address") {
    const auto results = parse<Parser>(ctx, "lla x5, msg\nla x6, msg");
    REQUIRE(results.size() == 2);
    // Without .option pic, la is equivalent to lla.
    for (const auto &[index, rd] : {std::pair{0, 5}, std::pair{1, 6}}) {
      CAPTURE(index);
      const auto macro = dynamic_cast<MacroInstantiation *>(results[index]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 2);
      const auto auipc = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[0]);
      const auto addi = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[1]);
      REQUIRE(auipc);
      REQUIRE(addi);
      CHECK((auipc->rd == rd && to_string(auipc->imm) == "%pcrel_hi(msg)"));
      CHECK(addi->mnemonic == riscv::ADDI);
      CHECK((addi->rd == rd && addi->rs1 == rd &&
             to_string(addi->imm) == "%pcrel_lo(.Lpcrel_hi" + std::to_string(index) + ")"));
    }
  }
  SECTION("Far control-flow transfers") {
    const auto results = parse<Parser>(ctx, "call f\ncall x5, f\ntail f\njump f, x7");
    REQUIRE(results.size() == 4);
    // call is chosen by its number of arguments, and call f links through ra (x1). tail uses t1 (x6), and neither tail
    // nor jump links (zero).
    struct Expected {
      int index;
      u8 rt, rd;
    };
    for (const auto &[index, rt, rd] : {Expected{0, 1, 1}, Expected{1, 5, 5}, Expected{2, 6, 0}, Expected{3, 7, 0}}) {
      CAPTURE(index);
      const auto macro = dynamic_cast<MacroInstantiation *>(results[index]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 2);
      const auto auipc = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[0]);
      const auto jalr = dynamic_cast<asmb_riscv::IntegerInstruction *>(macro->lines[1]);
      REQUIRE(auipc);
      REQUIRE(jalr);
      // The auipc's R_RISCV_CALL_PLT relocates both instructions, so the jalr holds 0 and needs no label.
      CHECK(!auipc->typed_attribute<SymbolDeclaration>());
      CHECK((auipc->rd == rt && to_string(auipc->imm) == "%call_plt(f)"));
      CHECK((jalr->rd == rd && jalr->rs1 == rt && to_string(jalr->imm) == "0"));
    }
  }
}

TEST_CASE("RISCV ASM pseudo-instruction errors",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv][!throws]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("Global loads/stores") {
    // Only when we have a limited number of arguments do we choose the macro expansion.
    CHECK(parse_errors<Parser>(ctx, "sw x5, 0(x6), x7") ==
          std::vector<std::string>{"1: sw: " + asmb::to_string(asmb::NullaryError::Token_MissingNewline)});
  }
  SECTION("Load immediate") {
    for (const auto &[source, message] :
         {std::pair{"li x5, l\nl:", "1: li requires a constant defined before use"},
          std::pair{"li x5, 0x100000000", "1: li requires a value which fits in 32 bits"}}) {
      CAPTURE(source);
      pepp::tc::asmb::Context local_ctx;
      CHECK(parse_errors<Parser>(local_ctx, source) == std::vector<std::string>{message});
    }
  }
}
