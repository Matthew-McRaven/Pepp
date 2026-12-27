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
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "core/langs/asmb_riscv/parser_error.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("RISCV ASM parser", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:riscv][!throws]") {
  using Lexer = pepp::langs::RISCVLexer;
  using Parser = pepp::tc::parser::RISCVParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  pepp::tc::AsmbContext ctx;
  SECTION("No input") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(" "));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<EmptyLine *>(results[0]));
  }
  SECTION("R Type: add x1, x2, x3") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("add x1, x2, x3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_r = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_r);
    CHECK(as_r->mnemonic.mn == riscv::ADD);
    CHECK(as_r->rd == 1);
    CHECK(as_r->rs1 == 2);
    CHECK(as_r->rs2 == 3);
  }
  SECTION("I Type: lw x1, 0(x3)") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("lw x1, 0(x3)"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_i = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_i);
    CHECK(as_i->mnemonic.mn == riscv::LW);
    CHECK(as_i->rd == 1);
    CHECK(as_i->rs1 == 3);
    CHECK(!is_empty(as_i->imm));
    CHECK(value_as<u32>(as_i->imm, *ctx.symbol_table()) == 0);
  }
  SECTION("I Type: addi x1, x7, 0xfeed") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("addi x1, x7, 0xfeed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_i = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_i);
    CHECK(as_i->mnemonic.mn == riscv::ADDI);
    CHECK(as_i->rd == 1);
    CHECK(as_i->rs1 == 7);
    CHECK(!is_empty(as_i->imm));
    CHECK(value_as<u32>(as_i->imm, *ctx.symbol_table()) == 0xfeed);
  }
  SECTION("S Type: sw x1, 0(x3)") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("sw x1, 0xfeed(x3)"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_s = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_s);
    CHECK(as_s->mnemonic.mn == riscv::SW);
    CHECK(as_s->rs2 == 1);
    CHECK(as_s->rs1 == 3);
    CHECK(!is_empty(as_s->imm));
    CHECK(value_as<u32>(as_s->imm, *ctx.symbol_table()) == 0xfeed);
  }
  SECTION("B Type: BEQ x5, x7, 15") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("BEQ x5, x7, 15"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_b = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_b);
    CHECK(as_b->mnemonic.mn == riscv::BEQ);
    CHECK(as_b->rs1 == 5);
    CHECK(as_b->rs2 == 7);
    CHECK(!is_empty(as_b->imm));
    CHECK(value_as<u32>(as_b->imm, *ctx.symbol_table()) == 15);
  }
  SECTION("Local labels") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".Lloop: addi x1, x1, -1\nbne x1, x0, .Lloop\na.b: beq x0, x0, a.b"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    const auto declared = results[0]->typed_attribute<SymbolDeclaration>();
    REQUIRE(declared);
    CHECK(declared->entry->name == ".Lloop");
    const auto branch = dynamic_cast<IntegerInstruction *>(results[1]);
    REQUIRE(branch);
    CHECK(to_string(branch->imm) == ".Lloop");
  }
  SECTION("J Type: JaL x31, -72") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("JaL x31, -72"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_j = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_j);
    CHECK(as_j->mnemonic.mn == riscv::JAL);
    CHECK(as_j->rd == 31);
    CHECK(!is_empty(as_j->imm));
    CHECK(value_as<i32>(as_j->imm, *ctx.symbol_table()) == -72);
  }
  SECTION("U Type: auipc x31, 0xcafe") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("auipc x31, 0xcafe"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto as_u = dynamic_cast<IntegerInstruction *>(results[0]);
    CHECK(as_u);
    CHECK(as_u->mnemonic.mn == riscv::AUIPC);
    CHECK(as_u->rd == 31);
    CHECK(!is_empty(as_u->imm));
    CHECK(value_as<u32>(as_u->imm, *ctx.symbol_table()) == 0xcafe);
  }
  SECTION("Immediates may be expressions") {
    pepp::tc::DiagnosticTable diag;
    auto p =
        Parser(ctx, data("addi x1, x2, 4 * 3 + 1\nlw x1, 8 + 4(x3)\naddi x1, x2, -1\nl: jal ra, l + 4\njal l + 4"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 5);
    const auto imm = [&](size_t index) { return dynamic_cast<IntegerInstruction *>(results[index])->imm; };
    CHECK(std::holds_alternative<Expression>(imm(0)));
    CHECK(value_as<i32>(imm(0), *ctx.symbol_table()) == 13);
    CHECK(to_string(imm(0)) == "4 * 3 + 1");
    // An expression ends at the parenthesized register.
    CHECK(value_as<i32>(imm(1), *ctx.symbol_table()) == 12);
    CHECK(dynamic_cast<IntegerInstruction *>(results[1])->rs1 == 3);
    // A signed decimal is still parsed as before.
    CHECK(std::get<Immediate>(imm(2)).radix == Radix::SignedDecimal);
    // Both forms of jal reach the expression, though one is tried and rolled back first.
    CHECK(to_string(imm(3)) == "l + 4");
    CHECK(to_string(imm(4)) == "l + 4");
    // A register tried as an immediate does not linger as a symbol.
    CHECK(!ctx.symbol_table()->exists("ra"));
    // Registers must not accidentally become symbols.
    CHECK(!ctx.symbol_table()->exists("x3"));
    CHECK(!ctx.symbol_table()->exists("x1"));
  }
  SECTION("Relocation modifiers") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("lui x1, %hi(0x12345FFF)\naddi x1, x1, %lo(0x12345FFF)"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    // %hi rounds up, since %lo's lower 12 bits are sign-extended: 0x12346000 - 1 == 0x12345FFF.
    CHECK(value_as<u32>(dynamic_cast<IntegerInstruction *>(results[0])->imm, *ctx.symbol_table()) == 0x12346);
    CHECK(value_as<i32>(dynamic_cast<IntegerInstruction *>(results[1])->imm, *ctx.symbol_table()) == -1);
    // Only the known modifiers may be named with a %.
    pepp::tc::DiagnosticTable unknown;
    (void)Parser(ctx, data("addi x1, x1, %nope(1)")).parse(unknown);
    CHECK(unknown.count() == 1);
  }
  SECTION("Constant expressions are checked as they are parsed") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("addi x1, x2, 1 / 0"));
    (void)p.parse(diag);
    CHECK(diag.count() == 1);
  }
}

TEST_CASE("RISCV ASM parser dot commands",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::langs::RISCVLexer;
  using Parser = pepp::tc::parser::RISCVParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  pepp::tc::AsmbContext ctx;

  SECTION(".ALIGN") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ALIGN 1"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto casted = dynamic_cast<DotAlign *>(results[0]);
      CHECK(casted);
      CHECK(casted->which == DotAlign::Which::Pow2);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("s: .ALIGN 3"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotAlign *>(results[0]));
    }
  }

  SECTION(".BALIGN") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".BALIGN 1"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotAlign *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("s: .BALIGN 3"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotAlign *>(results[0]));
    }
  }

  SECTION(".P2ALIGN") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".P2ALIGN 1"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotAlign *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("s: .P2ALIGN 3"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotAlign *>(results[0]));
    }
  }

  SECTION(".ASCII") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ASCII \"hi\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotLiteral *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ASCII \"\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotLiteral *>(results[0]));
    }
  }

  SECTION(".ASCIZ") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ASCIZ \"hi\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotLiteral *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".STRING \"\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotLiteral *>(results[0]));
    }
  }

  SECTION(".BLOCK") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".BLOCK 7"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotBlock *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ZERO 7"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotBlock *>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".skip 7"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<DotBlock *>(results[0]));
    }
  }

  SECTION(".BYTE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 255"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }

  SECTION(".BYTE 0") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 0"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }

  SECTION(".EQUATE") {
    pepp::tc::DiagnosticTable diag;
    // Equates are as wide as a word.
    auto p = Parser(ctx, data("s: .EQUATE 10\n"
                              "w: .EQUATE 0x12345678"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(dynamic_cast<DotEquate *>(results[0]));
    auto masked = ctx.symbol_table()->get("s").value()->value->value();
    CHECK(masked() == 10);
    CHECK(ctx.symbol_table()->get("w").value()->value->value()() == 0x12345678);
  }

  SECTION(".HALF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".HALF 0xFFFF"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }

  SECTION(".ORG") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".ORG 0xfeed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotOrg *>(results[0]));
  }

  SECTION(".SECTION") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".SECTION \".text\", \"rw\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".text");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".SECTION \".\", \"x\""));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".");
      CHECK(r0->flags.r == false);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == true);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".TEXT"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".text");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == true);
      CHECK(r0->flags.z == false);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".BSS"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".bss");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == true);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".data"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".data");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == false);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".rodata"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = dynamic_cast<DotSection *>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".rodata");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == false);
      CHECK(r0->flags.z == false);
    }
  }

  SECTION(".WORD") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".WORD 0xFEEDBEEF"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }
  SECTION("Data and .EQUATE  allow expressions") {
    pepp::tc::DiagnosticTable diag;
    auto p =
        Parser(ctx, data(".WORD 1 << 4\n.HALF 0xFF + 1\n.BYTE 'a' + 1\na: .EQUATE 2\nb: .EQUATE a * 3\n.WORD 'a'"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 6);
    const auto literal = [&](size_t index) { return dynamic_cast<DotLiteral *>(results[index])->argument.operand; };
    CHECK(value_as<u32>(literal(0), *ctx.symbol_table()) == 16);
    CHECK(value_as<u16>(literal(1), *ctx.symbol_table()) == 0x100);
    CHECK(value_as<u8>(literal(2), *ctx.symbol_table()) == 'b');
    CHECK(value_as<u32>(literal(5), *ctx.symbol_table()) == 'a');
    auto masked = ctx.symbol_table()->get("b").value()->value->value();
    CHECK(masked() == 6);
  }
  SECTION("Expression constraints for assembler directives") {
    // Equates cannot reference labels.
    for (const char *source : {"l: .WORD 0\nb: .EQUATE l + 1"}) {
      CAPTURE(source);
      pepp::tc::DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, data(source));
      (void)p.parse(diag);
      CHECK(diag.count() == 1);
    }
  }
  // Conditionals are shared with Pep/10, whose tests cover them in more depth.
  SECTION("Conditionals") {
    const auto parse = [](AsmbContext &local_ctx, const char *source, DiagnosticTable &diag) {
      return Parser(local_ctx, data(source)).parse(diag);
    };
    {
      // Skipped lines (including the .else) produce no IR, and an untaken .elseif has unevaluated arguments.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto results =
          Parser(local_ctx, data(".if 0x10000\n.byte 1\n.elseif undefined\n.byte 2\n.else\n.byte 3\n.endif"))
              .parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 4);
      CHECK(dynamic_cast<DotConditional *>(results[0]));
      const auto &taken = dynamic_cast<DotLiteral *>(results[1])->argument.operand;
      CHECK(value_as<u8>(taken, *local_ctx.symbol_table()) == 1);
      CHECK(dynamic_cast<DotConditional *>(results[2]));
      CHECK(dynamic_cast<DotConditional *>(results[3]));
    }
    {
      // A conditional nested in an untaken branch is skipped.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto results =
          parse(local_ctx, "k: .equ 0\n.if k\n.if 1\n.byte 1\n.endif\n.else\nadd x1, x2, x3\n.endif", diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 5);
      CHECK(dynamic_cast<IntegerInstruction *>(results[3]));
    }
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
      DiagnosticTable diag;
      const std::string source = "k: .equ 6\nl: .byte 0\nr: .equ " + expression + "\nm:";
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, pepp::tc::support::SeekableData{source});
      (void)p.parse(diag);
      REQUIRE(diag.count() == 0);
      CHECK(local_ctx.symbol_table()->get("r").value()->value->value()() == expected);
      // Arguments are not added to the symbol table.
      CHECK(!local_ctx.symbol_table()->exists("never"));
    }
    // %bitwidth counts a sign bit only for negative values allowing a range of [-2^(n-1), 2^n) for n bits.
    for (const auto &[expression, expected] : std::vector<std::pair<std::string, u64>>{
             {"%bitwidth(0)", 0},
             {"%bitwidth(5)", 3},
             {"%bitwidth(-1)", 1},
             {"%bitwidth(-2048)", 12},
             {"%bitwidth(-0x80000000)", 32},
             {"%bitwidth(0xFFFFFFFF)", 32},
             {"%bitwidth(0x100000000)", 33},
         }) {
      CAPTURE(expression);
      DiagnosticTable diag;
      const std::string source = "r: .equ " + expression;
      pepp::tc::AsmbContext local_ctx;
      auto p = Parser(local_ctx, pepp::tc::support::SeekableData{source});
      (void)p.parse(diag);
      REQUIRE(diag.count() == 0);
      CHECK(local_ctx.symbol_table()->get("r").value()->value->value()() == expected);
    }
    using RVPE = RISCVParserError;
    for (const auto &[source, error] : std::vector<std::pair<const char *, RVPE::NullaryError>>{
             {".if 0", RVPE::NullaryError::Conditional_Unterminated},
             {".endif", RVPE::NullaryError::Conditional_UnmatchedEndif},
             {".if 0\n.else\n.else\n.endif", RVPE::NullaryError::Conditional_MultipleElse},
             {"x: .word 0\n.if x", RVPE::NullaryError::Conditional_NotConstant},
         }) {
      CAPTURE(source);
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      (void)parse(local_ctx, source, diag);
      REQUIRE(diag.count() == 1);
      CHECK(diag.cbegin()->second.message == RVPE::to_string(error));
    }
    {
      // .error only triggers on taken branches
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      (void)parse(local_ctx, ".if 0\n.error \"skipped\"\n.endif\n.error \"user text\"", diag);
      REQUIRE(diag.count() == 1);
      CHECK(diag.cbegin()->second.message == "user text");
    }
  }
  // Macros are shared with Pep/10, whose tests cover them in depth.
  SECTION("Macros") {
    const auto parse = [](AsmbContext &local_ctx, const char *source, DiagnosticTable &diag) {
      return Parser(local_ctx, data(source)).parse(diag);
    };
    {
      // Arguments are substituted and symbol declaration moves into body. `ctx` keeps the symbol names alive.
      DiagnosticTable diag;
      auto p = Parser(ctx, data(".macro inc reg\naddi \\reg, \\reg, 1\n.endm\ntop: inc x5"));
      const auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 2);
      CHECK(dynamic_cast<InlineMacroDefinition *>(results[0]));
      const auto instantiation = dynamic_cast<MacroInstantiation *>(results[1]);
      REQUIRE(instantiation);
      REQUIRE(instantiation->arguments.size() == 1);
      CHECK(instantiation->arguments[0] == "x5");
      const auto flattened = parser::flatten_macros(ctx, results);
      REQUIRE(flattened.size() == 2);
      const auto symbol = dynamic_cast<SymbolLine *>(flattened[0]);
      REQUIRE(symbol);
      CHECK(symbol->symbol.entry->name == "top");
      const auto addi = dynamic_cast<IntegerInstruction *>(flattened[1]);
      REQUIRE(addi);
      CHECK(addi->rd == 5);
      CHECK(addi->rs1 == 5);
    }
    {
      // A conditional in a macro body may be nested in the caller's conditional.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto results = parse(local_ctx, ".macro m\n.if 1\n.byte 1\n.endif\n.endm\n.if 1\nm\n.endif", diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 4);
      CHECK(dynamic_cast<MacroInstantiation *>(results[2]));
    }
    {
      // A definition may hide its conditionals from listings, but not from source.
      const auto macros = ctx.macros();
      REQUIRE(macros->insert(
          std::make_shared<MacroDefinition>(MacroDefinition{"m", {}, ".if 1\n.byte 1\n.endif", true, false})));
      DiagnosticTable diag;
      const auto results = Parser(ctx, data("m")).parse(diag);
      REQUIRE(diag.count() == 0);
      const auto macro = dynamic_cast<MacroInstantiation *>(results[0]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 3);
      using namespace bits;
      for (const auto &line : macro->lines) {
        CAPTURE(line->type());
        if (line->type() == DotConditional::TYPE) CHECK(any(line->line_flags & MachineIR::Flags::HiddenFromListing));
        else CHECK(!any(line->line_flags & MachineIR::Flags::HiddenFromListing));
        CHECK(!any(line->line_flags & MachineIR::Flags::HiddenFromSource));
      }
    }
    {
      // A name may have one definition per number of arguments.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto results =
          parse(local_ctx, ".macro m a\n.byte \\a\n.endm\n.macro m a, b\n.half \\b\n.endm\nm 1\nm 2, 3", diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 4);
      const auto one = dynamic_cast<MacroInstantiation *>(results[2]);
      const auto two = dynamic_cast<MacroInstantiation *>(results[3]);
      REQUIRE(one);
      REQUIRE(two);
      CHECK(one->macro->arguments.size() == 1);
      CHECK(two->macro->arguments.size() == 2);
      // No definition has three arguments.
      DiagnosticTable wrong;
      pepp::tc::AsmbContext wrong_ctx;
      (void)parse(wrong_ctx, ".macro m a\n.byte \\a\n.endm\nm 1, 2, 3", wrong);
      REQUIRE(wrong.count() == 1);
      std::string name = "m";
      CHECK(wrong.cbegin()->second.message ==
            RISCVParserError::to_string(RISCVParserError::UnaryError::Macro_WrongArgumentCount, name));
    }
    using RVPE = RISCVParserError;
    for (const auto &[source, error] : std::vector<std::pair<const char *, RVPE::NullaryError>>{
             {".macro m\nm\n.endm\nm", RVPE::NullaryError::Macro_ExcessiveRecursion},
             {".macro m\nadd x1, x2, x3", RVPE::NullaryError::Macro_Unterminated},
             {".endm", RVPE::NullaryError::Macro_UnmatchedEndm},
         }) {
      CAPTURE(source);
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      (void)parse(local_ctx, source, diag);
      REQUIRE(diag.count() == 1);
      CHECK(diag.cbegin()->second.message == RVPE::to_string(error));
    }
    {
      // Report an error in a nested expansion at the outermost instantiation.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto file = local_ctx.sources().find_or_add("nested.s");
      (void)Parser(local_ctx, data(".macro in\nadd x1\n.endm\n.macro out\nin\n.endm\nout"), file).parse(diag);
      REQUIRE(diag.count() == 1);
      CHECK((diag.cbegin()->first.file == file && diag.cbegin()->first.physical_line() == 7));
    }
    {
      // Locate an unrecognized token that starts a line.
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      (void)Parser(local_ctx, data("nop\n  foo x1")).parse(diag);
      REQUIRE(diag.count() == 1);
      CHECK(diag.cbegin()->first.span.lower() == support::Location{1, 2});
    }
  }
}

TEST_CASE("RISCV ASM parser symbol-only lines",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:riscv][!throws]") {
  using Parser = pepp::tc::parser::RISCVParser;
  using namespace pepp::tc;
  pepp::tc::AsmbContext ctx;
  pepp::tc::DiagnosticTable diag;
  // Symbol-only lines (with and without comments) interleaved with other line types.
  auto p = Parser(ctx, data("a: # first\n"
                            "b:\n"
                            "# note\n"
                            "\n"
                            "c: add x1, x2, x3\n"
                            "d:\n"
                            ".WORD 0xFEEDBEEF\n"
                            "e:"));
  auto results = p.parse(diag);
  CHECK(diag.count() == 0);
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
  REQUIRE(dynamic_cast<IntegerInstruction *>(results[4]));
  CHECK(results[4]->typed_attribute<SymbolDeclaration>()->entry->name == "c");
  symbol_line(5, "d");
  REQUIRE(dynamic_cast<DotLiteral *>(results[6]));
  // A symbol-only line's symbol does not belong to the following line.
  CHECK(!results[6]->typed_attribute<SymbolDeclaration>());
  symbol_line(7, "e");
}

TEST_CASE("RISCV ASM pseudo-instructions",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:riscv]") {
  using Parser = pepp::tc::parser::RISCVParser;
  using namespace pepp::tc;
  pepp::tc::AsmbContext ctx;
  SECTION("Multi-instruction pseudo-instructions expand as macros") {
    DiagnosticTable diag;
    auto p = Parser(ctx, data("sext.b x1, x2"));
    const auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    const auto macro = dynamic_cast<MacroInstantiation *>(results[0]);
    REQUIRE(macro);
    REQUIRE(macro->lines.size() >= 2);
    const auto slli = dynamic_cast<IntegerInstruction *>(macro->lines[0]);
    const auto srai = dynamic_cast<IntegerInstruction *>(macro->lines[1]);
    REQUIRE(slli);
    REQUIRE(srai);
    CHECK(slli->mnemonic.mn == riscv::SLLI);
    CHECK((slli->rd == 1 && slli->rs1 == 2 && value_as<u32>(slli->imm, *ctx.symbol_table()) == 24));
    CHECK(srai->mnemonic.mn == riscv::SRAI);
    CHECK((srai->rd == 1 && srai->rs1 == 1 && value_as<u32>(srai->imm, *ctx.symbol_table()) == 24));
  }
  SECTION("Global loads/stores") {
    DiagnosticTable diag;
    auto p = Parser(ctx, data("lw x5, msg\nsw x5, msg, x6\nlw x5, 0(x6)\nsw x5, 0(x6)"));
    const auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    const auto lines = [&](int index) {
      const auto macro = dynamic_cast<MacroInstantiation *>(results[index]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 2);
      const auto auipc = dynamic_cast<IntegerInstruction *>(macro->lines[0]);
      REQUIRE(auipc);
      CHECK(to_string(auipc->imm) == "%pcrel_hi(msg)");
      return std::pair{auipc, macro->lines[1]};
    };
    // A load's auipc writes its rd, while a store's writes the scratch rt.
    const auto [load_auipc, load_line] = lines(0);
    const auto lw = dynamic_cast<IntegerInstruction *>(load_line);
    REQUIRE(lw);
    CHECK((load_auipc->rd == 5 && lw->rd == 5 && lw->rs1 == 5 && to_string(lw->imm) == "%pcrel_lo(.Lpcrel_hi0)"));
    const auto [store_auipc, store_line] = lines(1);
    const auto sw = dynamic_cast<IntegerInstruction *>(store_line);
    REQUIRE(sw);
    CHECK((store_auipc->rd == 6 && sw->rs2 == 5 && sw->rs1 == 6 && to_string(sw->imm) == "%pcrel_lo(.Lpcrel_hi1)"));
    // Prefers matching the instruction alternative when possible.
    CHECK(dynamic_cast<IntegerInstruction *>(results[2]));
    CHECK(dynamic_cast<IntegerInstruction *>(results[3]));
    // Only when we have a limited number of arguments do we choose the macro expansion.
    using RVPE = RISCVParserError;
    DiagnosticTable wrong;
    (void)Parser(ctx, data("sw x5, 0(x6), x7")).parse(wrong);
    REQUIRE(wrong.count() == 1);
    CHECK(wrong.cbegin()->second.message == RVPE::to_string(RVPE::NullaryError::Token_MissingNewline));
  }
  SECTION("Pseudo-instructions are case-insensitive, like instructions") {
    for (const char *source : {"LI x5, 1", "SEXT.B x1, x2", "Lw x5, msg"}) {
      CAPTURE(source);
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      const auto results = Parser(local_ctx, data(source)).parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(dynamic_cast<MacroInstantiation *>(results[0]));
    }
  }
  SECTION("Load immediate") {
    // The (instruction) lines of the macro instantiation for li.
    pepp::tc::AsmbContext local_ctx;
    const auto expand = [&](const char *source) {
      DiagnosticTable diag;
      const auto results = Parser(local_ctx, data(source)).parse(diag);
      REQUIRE(diag.count() == 0);
      const auto macro = dynamic_cast<MacroInstantiation *>(results.back());
      REQUIRE(macro);
      std::vector<IntegerInstruction *> ret;
      for (const auto &line : macro->lines)
        if (auto instruction = dynamic_cast<IntegerInstruction *>(line)) ret.push_back(instruction);
      return ret;
    };

    // imm fits in low-12 bits
    for (const auto &[source, imm] :
         {std::pair{"li x5, 5", 5}, std::pair{"li x5, -2048", -2048}, std::pair{"li x5, 0xFFFFFFFF", -1}}) {
      CAPTURE(source);
      const auto lines = expand(source);
      REQUIRE(lines.size() == 1);
      CHECK(lines[0]->mnemonic.mn == riscv::ADDI);
      CHECK(
          (lines[0]->rd == 5 && lines[0]->rs1 == 0 && value_as<i32>(lines[0]->imm, *local_ctx.symbol_table()) == imm));
    }
    // imm fits in only hi-20
    const auto upper = expand("li x5, 0x10000");
    REQUIRE(upper.size() == 1);
    CHECK(upper[0]->mnemonic.mn == riscv::LUI);
    CHECK((upper[0]->rd == 5 && value_as<u32>(upper[0]->imm, *local_ctx.symbol_table()) == 0x10));

    // Otherwise a lui+addi pair
    const auto pair = expand("k: .equ 0x7FF\nli x5, k + 1");
    REQUIRE(pair.size() == 2);
    CHECK(pair[0]->mnemonic.mn == riscv::LUI);
    CHECK((pair[0]->rd == 5 && value_as<u32>(pair[0]->imm, *local_ctx.symbol_table()) == 1));
    CHECK(pair[1]->mnemonic.mn == riscv::ADDI);
    CHECK((pair[1]->rd == 5 && pair[1]->rs1 == 5 && value_as<i32>(pair[1]->imm, *local_ctx.symbol_table()) == -2048));

    for (const auto &[source, message] :
         {std::pair{"li x5, l\nl:", "li requires a constant defined before use"},
          std::pair{"li x5, 0x100000000", "li requires a value which fits in 32 bits"}}) {
      CAPTURE(source);
      DiagnosticTable diag;
      pepp::tc::AsmbContext local_ctx;
      (void)Parser(local_ctx, data(source)).parse(diag);
      REQUIRE(diag.count() == 1);
      CHECK(diag.cbegin()->second.message == message);
    }
  }
  SECTION("Flattened expansions have updates source intervals") {
    DiagnosticTable diag;
    const auto flattened =
        parser::flatten_macros(ctx, Parser(ctx, data("add x1, x2, x3\nli x5, 0x12345678")).parse(diag));
    REQUIRE(diag.count() == 0);
    // li needs to be lui+addi
    REQUIRE(flattened.size() >= 3);
    CHECK(flattened[0]->location.span.lower().row == 0);
    // Both lui+addi are treated as being on line 1.
    for (size_t it = 1; it < flattened.size(); ++it) CHECK(flattened[it]->location.span.lower().row == 1);
  }
  SECTION("Load address") {
    DiagnosticTable diag;
    auto p = Parser(ctx, data("lla x5, msg\nla x6, msg"));
    const auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    // Without .option pic, la is equivalent to lla.
    for (const auto &[index, rd] : {std::pair{0, 5}, std::pair{1, 6}}) {
      CAPTURE(index);
      const auto macro = dynamic_cast<MacroInstantiation *>(results[index]);
      REQUIRE(macro);
      REQUIRE(macro->lines.size() == 2);
      const auto auipc = dynamic_cast<IntegerInstruction *>(macro->lines[0]);
      const auto addi = dynamic_cast<IntegerInstruction *>(macro->lines[1]);
      REQUIRE(auipc);
      REQUIRE(addi);
      CHECK((auipc->rd == rd && to_string(auipc->imm) == "%pcrel_hi(msg)"));
      CHECK(addi->mnemonic.mn == riscv::ADDI);
      CHECK((addi->rd == rd && addi->rs1 == rd &&
             to_string(addi->imm) == "%pcrel_lo(.Lpcrel_hi" + std::to_string(index) + ")"));
    }
  }
  SECTION("Far control-flow transfers") {
    DiagnosticTable diag;
    auto p = Parser(ctx, data("call f\ncall x5, f\ntail f\njump f, x7"));
    const auto results = p.parse(diag);
    CHECK(diag.count() == 0);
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
      const auto auipc = dynamic_cast<IntegerInstruction *>(macro->lines[0]);
      const auto jalr = dynamic_cast<IntegerInstruction *>(macro->lines[1]);
      REQUIRE(auipc);
      REQUIRE(jalr);
      // The auipc's R_RISCV_CALL_PLT relocates both instructions, so the jalr holds 0 and needs no label.
      CHECK(!auipc->typed_attribute<SymbolDeclaration>());
      CHECK((auipc->rd == rt && to_string(auipc->imm) == "%call_plt(f)"));
      CHECK((jalr->rd == rd && jalr->rs1 == rt && to_string(jalr->imm) == "0"));
    }
  }
}
