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
#include <map>
#include <string>
#include <tuple>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/ir_linear/line_empty.hpp"
#include "core/compile/ir_linear/line_macro.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
#include "core/compile/ir_value/expression.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/parser_error.hpp"
#include "spdlog/spdlog.h"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pepp ASM parser", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;
  SECTION("No input") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(" "), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<EmptyLine>(results[0]));
  }
  SECTION("Empty lines") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("   \n   "), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(std::dynamic_pointer_cast<EmptyLine>(results[0]));
    CHECK(std::dynamic_pointer_cast<EmptyLine>(results[1]));
  }
  SECTION("Monadic instructions") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("NOTA"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = std::dynamic_pointer_cast<MonadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "NOTA");
  }
  SECTION("Monadic instructions declaring symbols") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("symb: NOTA"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = std::dynamic_pointer_cast<MonadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "NOTA");
    auto attr = r0->attribute(SymbolDeclaration::TYPE);
    REQUIRE(attr);
    auto sym = (SymbolDeclaration *)attr;
    CHECK(sym->entry->name == "symb");
    CHECK(sym->entry->is_singly_defined());
  }
  SECTION("Symbol too long") {
    const auto message = PepParserError::to_string(PepParserError::NullaryError::SymbolDeclaration_TooLong);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n abcdefghij: .EQUATE 10"), std::make_shared<MR>());
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 1);
    CHECK(diag.count(Severity::Fatal) == 0);
    CHECK(diag.begin()->second.message == message);
    REQUIRE(results.size() == 2);
    CHECK(std::dynamic_pointer_cast<DotEquate>(results[1]));

    // A warning must not reject a macro that shares its name with an instruction.
    auto mr = std::make_shared<MR>();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"NOTA", {{.name = "x"}}, "abcdefghij: .byte \\x\n"}));
    pepp::tc::DiagnosticTable expanded;
    // `ctx` already defines `abcdefghij`, which the expansion declares.
    pepp::tc::AsmbContext expansion_ctx;
    auto shared = Parser(expansion_ctx, data("NOTA 5"), mr).parse(expanded);
    REQUIRE(expanded.count() == 1);
    CHECK(expanded.begin()->second.message == message);
    REQUIRE(shared.size() == 1);
    CHECK(std::dynamic_pointer_cast<MacroInstantiation>(shared[0]));
  }
  SECTION("Dyadic instructions") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("ADDA 10,i"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = std::dynamic_pointer_cast<DyadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "ADDA");
    CHECK(r0->addr_mode.addr_mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(*r0->argument.operand));
  }
  SECTION("Dyadic instructions with optional addressing modes") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("BR 10"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = std::dynamic_pointer_cast<DyadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "BR");
    CHECK(r0->addr_mode.addr_mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(*r0->argument.operand));
  }
  SECTION("Expression operands") {
    pepp::tc::DiagnosticTable diag;
    auto p =
        Parser(ctx, data("LDWA 5 - 3,i\nLDWA -3,i\nLDWA 0x10,i\nLDWA (7),i\nLDWA sym + 1,d\nLDWA -0x10,i\nLDWA - 3,i"),
               std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 7);
    const auto arg = [&](size_t index) {
      auto line = std::dynamic_pointer_cast<DyadicInstruction>(results[index]);
      REQUIRE(line);
      return *line->argument.operand;
    };
    const auto expression = [&](size_t index) {
      auto ret = arg(index);
      REQUIRE(std::holds_alternative<pepp::tc::Expression>(ret));
      return ret;
    };
    const auto radix = [&](size_t index) { return std::get<pepp::tc::Immediate>(arg(index)).radix; };
    const auto &symtab = *ctx.symbol_table();
    CHECK(value_as<i16>(expression(0), symtab) == 2);
    CHECK(to_string(expression(0)) == "5 - 3");
    // Atoms are not expressions.
    CHECK(radix(1) == pepp::tc::Radix::SignedDecimal);
    CHECK(radix(2) == pepp::tc::Radix::Hexadecimal);
    // Parens make what would otherwise be an atom into an expression.
    CHECK(value_as<i16>(expression(3), symtab) == 7);
    CHECK(to_string(expression(3)) == "(7)");
    // Symbols are referenced in the symbol table as they are parsed.
    CHECK(!pepp::tc::expr::is_constant_expression(*std::get<pepp::tc::Expression>(expression(4)).tree));
    CHECK(ctx.symbol_table()->exists("sym"));
    // Only a sign over a decimal lowers to a SignedDecimal, whether or not it is spaced.
    CHECK(value_as<u16>(expression(5), symtab) == 0xFFF0);
    CHECK(radix(6) == pepp::tc::Radix::SignedDecimal);
    CHECK(value_as<i16>(arg(6), symtab) == -3);
  }
  SECTION("Expressions evaluate symbols but onlt fold constants") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("k: .EQUATE 2\nx: LDWA 10,i\nBR x + k * 3"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    (void)pepp::tc::pepp_assign_addresses(diag, split.grouped_ir); // Gives x its address and k its value.
    const auto line = std::dynamic_pointer_cast<DyadicInstruction>(results[2]);
    REQUIRE(line);
    const auto *expression = std::get_if<pepp::tc::Expression>(&*line->argument.operand);
    REQUIRE(expression);
    // x is at 0, so x + 2 * 3 is 6.
    CHECK(evaluate(*line->argument.operand, *ctx.symbol_table()).value().bits == 6);
    // x is relocatable and must not be constant folded.
    const auto folded =
        pepp::tc::expr::fold_constants(*expression->tree, expression->default_type,
                                       pepp::ast::constants_of(*ctx.symbol_table(), expression->default_type));
    CHECK(pepp::tc::expr::to_postfix(folded) == "x 6 +");
  }
  SECTION("Dyadic instructions with large argument") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("BR 0xffff"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = std::dynamic_pointer_cast<DyadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "BR");
    CHECK(r0->addr_mode.addr_mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(*r0->argument.operand));
  }
  SECTION("Dyadic instructions with symbolic argument") {
    pepp::tc::DiagnosticTable diag;
    // GNU as identifiers may contain '.', and '.L<name>:' declares a local label.
    const auto source = "this:BR this,x\nmain.0: .BLOCK 2\nLDWA main.0,d\n.L3: .EQUATE 2\n.L4: BR .L4\n.WORD 1\n\n;c";
    // The assembler's file ID must not reuse the compiler's.
    support::SourceFileTable sources;
    const auto first = sources.find_or_add("main.c");
    pepp::tc::AsmbContext symbolic_ctx(sources);
    const auto file = symbolic_ctx.sources().find_or_add("symbolic.pep");
    CHECK(file != first);
    CHECK(sources.size() == 2);
    auto p = Parser(symbolic_ctx, data(source), std::make_shared<MR>(), pep::pep10::dialect(), file);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 8);
    // statement() sets the location of empty, comment, and other lines in separate branches.
    for (const auto &line : results) CHECK(line->location.file == file);
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[5]));
    auto r0 = std::dynamic_pointer_cast<DyadicInstruction>(results[0]);
    REQUIRE(r0);
    CHECK(r0->mnemonic.name == "BR");
    CHECK(r0->addr_mode.addr_mode == pep::AddrMode::X);
    CHECK(std::holds_alternative<pepp::tc::SymbolReference>(*r0->argument.operand));
  }
}

TEST_CASE("Pepp ASM parser dot commands",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;

  SECTION(".ALIGN") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ALIGN 1"), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto casted = std::dynamic_pointer_cast<DotAlign>(results[0]);
      CHECK(casted);
      CHECK(casted->which == DotAlign::Which::ByteCount);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("s: .ALIGN 4"), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto casted = std::dynamic_pointer_cast<DotAlign>(results[0]);
      CHECK(casted);
      CHECK(casted->which == DotAlign::Which::ByteCount);
    }
  }

  SECTION(".ASCII") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ASCII \"hi\""), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(std::dynamic_pointer_cast<DotLiteral>(results[0]));
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".ASCII \"\""), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      CHECK(std::dynamic_pointer_cast<DotLiteral>(results[0]));
    }
  }

  SECTION(".BLOCK") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BLOCK 7"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotBlock>(results[0]));
  }

  SECTION(".BYTE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 255"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[0]));
  }

  SECTION(".BYTE0") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 0"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[0]));
  }

  SECTION(".EQUATE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("s: .EQUATE 10"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotEquate>(results[0]));
  }
  SECTION(".EQUATE may be used in a later .EQUATE's expression") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("a: .EQUATE 2\nb: .EQUATE a * 3 + 1\nc: .EQUATE b"), std::make_shared<MR>());
    (void)p.parse(diag);
    CHECK(diag.count() == 0);
    const auto value = [&](const char *name) {
      auto masked = ctx.symbol_table()->get(name).value()->value->value();
      return masked();
    };
    CHECK(value("b") == 7);
    CHECK(value("c") == 7);
  }

  SECTION(".EXPORT") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".EXPORT charIn"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotAnnotate>(results[0]));
  }

  SECTION(".END") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".END ;done"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto end = std::dynamic_pointer_cast<DotAnnotate>(results[0]);
    REQUIRE(end);
    CHECK(end->which == DotAnnotate::Which::END);
  }

  SECTION(".INPUT") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".INPUT charIn"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotAnnotate>(results[0]));
  }

  SECTION(".ORG") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".ORG 0xfeed"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotOrg>(results[0]));
  }

  SECTION(".OUTPUT") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".OUTPUT charOut"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotAnnotate>(results[0]));
  }

  SECTION(".SECTION") {
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".SECTION \".text\", \"rw\""), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = std::dynamic_pointer_cast<DotSection>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".text");
      CHECK(r0->flags.r == true);
      CHECK(r0->flags.w == true);
      CHECK(r0->flags.x == false);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data(".SECTION \".\", \"x\""), std::make_shared<MR>());
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto r0 = std::dynamic_pointer_cast<DotSection>(results[0]);
      REQUIRE(r0);
      CHECK(r0->name.value == ".");
      CHECK(r0->flags.r == false);
      CHECK(r0->flags.w == false);
      CHECK(r0->flags.x == true);
    }
  }
  SECTION(".SCALL") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".SCALL feed"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotAnnotate>(results[0]));
  }

  SECTION(".WORD") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".WORD 0xFFFF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[0]));
  }

  SECTION("Trivial true .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.BYTE 5\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
  }
  SECTION(".IF using earlier .EQUATE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("k: .EQUATE 2\n.IF k * 3 == 6\n.BYTE 5\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[2]));
  }
  SECTION(".ELSEIF argument only evaluated if no previous branches taken") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.BYTE 5\n.ELSEIF undefined\n.BYTE 6\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
  }
  SECTION("Trivial false .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 0\n.BYTE 5\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
  }

  SECTION("Trivial nested true-true .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.IF 1\n.BYTE 5\n.endif\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 5);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[4]));
  }
  SECTION("Trivial nested true-false .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n .IF 0\n .BYTE 5\n .endif\n .ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
  }
  SECTION("Trivial nested false-false .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 0\n .IF 0\n .BYTE 5\n .ENDIF\n .ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
  }
  SECTION("Trivial nested false-true .IF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 0\n.IF 1\n.BYTE 5\n.ENDIF\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
  }

  SECTION("Trivial false .IF + true elseif") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 0\n.BYTE 5\n.byte 5\n.ELSEIF 1\n .WORD 1\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
  }
  SECTION("Trivial true .IF + true elseif") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.BYTE 5\n.ELSEIF 1\n .WORD 1\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
  }
  SECTION("Ignore not-taken .ELSEIF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.BYTE 5\n.ELSEIF 1\n .WORD 1\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
  }
  SECTION("Ignore not-taken .ELSE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".IF 1\n.BYTE 5\n.ELSEIF 1\n .WORD 1\n.ELSE\n.WORD 5\n.ENDIF"), std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 4);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
  }
  SECTION("nested ELSEIF") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(R"(.IF 0
    	.align
		.ELSEIF 1	
			.IF 0
				.align 2
			.ELSEIF 1
				.word 2
			.endif
		.ENDIF)"),
                    std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 7);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[4]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[5]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[6]));
  }
  SECTION("nested ELSE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(R"(.IF 0
    	.align
		.ELSEIF 0
    .ELSE	
			.IF 0
				.align 2
			.ELSEIF 0
      .ELSE
				.word 2
			.endif
		.ENDIF)"),
                    std::make_shared<MR>());
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 9);
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[0]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[1]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[2]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[3]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[4]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[5]));
    CHECK(std::dynamic_pointer_cast<DotLiteral>(results[6]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[7]));
    CHECK(std::dynamic_pointer_cast<DotConditional>(results[8]));
  }
}

TEST_CASE("Pepp ASM parser with macros instantiations",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;
  SECTION("nullary macro") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto macro = std::make_shared<MacroDefinition>(MacroDefinition{"@TEST", {}, ".byte 15\n"});
    mr->insert(macro);
    auto p = Parser(ctx, data("@TEST"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<MacroInstantiation>(results[0]));
  }
  SECTION("unary macro") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto macro = std::make_shared<MacroDefinition>(MacroDefinition{"@TEST", {{.name = "feed"}}, ".byte \\feed\n"});
    mr->insert(macro);
    auto p = Parser(ctx, data("@TEST 15"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    for (const auto &d : diag) SPDLOG_WARN("Diagnostic:  {}", d.second.message);
    REQUIRE(results.size() == 1);
    auto as_mi = std::dynamic_pointer_cast<MacroInstantiation>(results[0]);
    CHECK(as_mi);
    CHECK(as_mi->lines.size() == 1);
    auto as_mi_line0 = std::dynamic_pointer_cast<DotLiteral>(as_mi->lines[0]);
    REQUIRE(as_mi_line0);
    CHECK(value_as<u16>(*as_mi_line0->argument.operand, *ctx.symbol_table()) == 15);
  }
  SECTION("macros may opt out of expansion comments") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"@ON", {}, ".byte 1\n"}));
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"@OFF", {}, ".byte 2\n", false}));
    auto p = Parser(ctx, data("@ON\n@OFF"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    // c for a comment line, b for a .BYTE.
    const auto lines = [](const IRProgram &program) {
      std::string ret;
      for (const auto &line : program)
        if (std::dynamic_pointer_cast<CommentLine>(line)) ret += 'c';
        else if (std::dynamic_pointer_cast<DotLiteral>(line)) ret += 'b';
      return ret;
    };

    CHECK(lines(parser::flatten_macros(ctx, results, true)) == "cbcb");
    CHECK(lines(parser::flatten_macros(ctx, results, false)) == "bb");
  }
  SECTION("instructions and macros can share a name") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"NOTA", {{.name = "x"}}, ".byte \\x\n"}));
    auto p = Parser(ctx, data("NOTA\nNOTA 5"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    // The instruction is preferred when the operands fit it.
    CHECK(std::dynamic_pointer_cast<MonadicInstruction>(results[0]));
    CHECK(std::dynamic_pointer_cast<MacroInstantiation>(results[1]));
  }
  SECTION("prefer instructions over macros when reporting errors") {
    using PE = pepp::tc::PepParserError;
    using NE = PE::NullaryError;
    auto mr = std::make_shared<MR>();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"ADDA", {{.name = "x"}}, ".byte \\x,\n"}));
    // The first expands to an invalid line; the second has no 3-argument macro.
    auto [source, expected] = GENERATE(std::make_tuple("ADDA 10", NE::AddressingMode_Required),
                                       std::make_tuple("ADDA 10,j,k", NE::AddressingMode_Invalid));
    CAPTURE(source);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(source), mr);
    p.parse(diag);
    std::vector<std::string> messages;
    for (const auto &[_, diagnostic] : diag) messages.emplace_back(diagnostic.message);
    CHECK(messages == std::vector<std::string>{PE::to_string(expected)});
  }
  SECTION("a conditional in a macro body may be nested in the caller's conditional") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"@TEST", {}, ".IF 1\n.BYTE 1\n.ENDIF\n"}));
    auto p = Parser(ctx, data(".IF 1\n@TEST\n.ENDIF"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    CHECK(std::dynamic_pointer_cast<MacroInstantiation>(results[1]));
  }
}

TEST_CASE("Pepp ASM parser with macros definitions",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;
  SECTION("nullary macro") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto p = Parser(ctx, data(".macro @TEST\n.byte 0xfe\n.endm"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<InlineMacroDefinition>(results[0]));
    CHECK(mr->contains("@TEST"));
    CHECK(mr->find("@TEST")->arguments.empty());
    CHECK(mr->find("@TEST")->body == ".byte 0xfe");
  }
  SECTION("unary macro") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto p = Parser(ctx, data(".macro @TEST feed\n.byte \\feed\n.endm"), mr);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(std::dynamic_pointer_cast<InlineMacroDefinition>(results[0]));
    CHECK(mr->contains("@TEST"));
    CHECK(mr->find("@TEST")->arguments.size() == 1);
    CHECK(mr->find("@TEST")->arguments.at(0).name == "feed");
    CHECK(mr->find("@TEST")->body == ".byte \\feed");
  }
  SECTION("\\@ increments as expected") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto md = std::make_shared<MacroDefinition>();
    md->name = "@TEST";
    md->body = ".byte \\@";
    CHECK(mr->insert(md));
    auto p = Parser(ctx, data("@TEST\n@TEST\n@TEST"), mr);
    auto parsed = p.parse(diag);
    CHECK(diag.count() == 0);
    for (const auto &d : diag) SPDLOG_WARN("Diagnostic:  {}", d.second.message);
    REQUIRE(parsed.size() == 3);
    auto flattened = parser::flatten_macros(ctx, parsed);
    CHECK(flattened.size() == 3);
    for (int it = 0; it < 3; it++) {
      auto ptr = std::dynamic_pointer_cast<DotLiteral>(flattened[it]);
      REQUIRE(ptr);
      CHECK(value_as<u16>(*ptr->argument.operand, *ctx.symbol_table()) == it);
    }
  }
  SECTION("\\+ increments as expected") {
    pepp::tc::DiagnosticTable diag;
    auto mr = std::make_shared<MR>();
    auto md1 = std::make_shared<MacroDefinition>();
    md1->name = "@TEST1";
    md1->body = ".byte \\+";
    CHECK(mr->insert(md1));
    auto md2 = std::make_shared<MacroDefinition>();
    md2->name = "@TEST2";
    md2->body = ".byte \\+";
    CHECK(mr->insert(md2));
    auto p = Parser(ctx, data("@TEST1\n@TEST2\n@TEST1"), mr);
    auto parsed = p.parse(diag);
    CHECK(diag.count() == 0);
    for (const auto &d : diag) SPDLOG_WARN("Diagnostic:  {}", d.second.message);
    REQUIRE(parsed.size() == 3);
    auto flattened = parser::flatten_macros(ctx, parsed);
    CHECK(flattened.size() == 3);
    auto ptr0 = std::dynamic_pointer_cast<DotLiteral>(flattened[0]);
    REQUIRE(ptr0);
    CHECK(value_as<u16>(*ptr0->argument.operand, *ctx.symbol_table()) == 0);
    auto ptr1 = std::dynamic_pointer_cast<DotLiteral>(flattened[1]);
    REQUIRE(ptr1);
    CHECK(value_as<u16>(*ptr1->argument.operand, *ctx.symbol_table()) == 0);
    auto ptr2 = std::dynamic_pointer_cast<DotLiteral>(flattened[2]);
    REQUIRE(ptr2);
    CHECK(value_as<u16>(*ptr2->argument.operand, *ctx.symbol_table()) == 1);
  }
}

namespace {
struct Expect {
  const char *name;
  u64 address, size;
  pepp::core::symbol::Type type;
};
} // namespace
TEST_CASE("Pepp ASM symbol-only lines", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
  using Type = pepp::core::symbol::Type;
  using MR = pepp::tc::MacroRegistry;
  using namespace pepp::tc;
  pepp::tc::AsmbContext ctx;
  const auto source = ".SECTION \".text\", \"rwx\"\n"
                      "LDWA 10,d\n" // 0x0
                      "a: ;first\n" // a, b: target the SUBA, across a comment and a blank
                      "b:\n"
                      ";note\n"
                      "\n"
                      "SUBA 10,d\n"    // 0x3
                      "c:\n"           // alias of symbol d
                      "d: LDWA 10,d\n" // 0x6
                      "f:\n"           // Target suba at 0x9
                      "g:\n"
                      ".SECTION \".data\", \"rw\"\n"
                      "e:\n"
                      ".WORD 5\n" // 0x0
                      "h:\n"      // 0-sized at the end of B
                      ".SECTION \".text\", \"rwx\"\n"
                      "SUBA 10,d"; // 0x9, after g/f labels
  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(source), std::make_shared<MR>());
  auto lines = p.parse(diag);
  CHECK(diag.count() == 0);
  REQUIRE(lines.size() == 17);

  const auto symbol_line = [&](size_t index, const char *name) {
    auto line = std::dynamic_pointer_cast<SymbolLine>(lines[index]);
    REQUIRE(line);
    CHECK(line->symbol.entry->name == name);
    return line;
  };
  CHECK(symbol_line(2, "a")->typed_attribute<Comment>());
  CHECK(!symbol_line(3, "b")->typed_attribute<Comment>());
  CHECK(std::dynamic_pointer_cast<CommentLine>(lines[4]));
  CHECK(std::dynamic_pointer_cast<EmptyLine>(lines[5]));
  symbol_line(7, "c");
  CHECK(std::dynamic_pointer_cast<DyadicInstruction>(lines[8]));
  CHECK(lines[8]->typed_attribute<SymbolDeclaration>()->entry->name == "d");
  symbol_line(9, "f");
  symbol_line(10, "g");
  symbol_line(12, "e");
  CHECK(!lines[13]->typed_attribute<SymbolDeclaration>());
  symbol_line(14, "h");

  // Each label takes its target's location. Each section starts at 0, so A=[0..12) and B=[0..2).
  auto flat = pepp::tc::parser::flatten_macros(ctx, lines);
  auto split = pepp_split_to_sections(diag, flat, *ctx.symbol_table());
  CHECK(diag.count() == 0);
  auto &sections = split.grouped_ir;
  auto addresses = pepp_assign_addresses(diag, sections);
  (void)pepp_to_object_code(diag, addresses, sections, *ctx.symbol_table());
  const std::vector<Expect> expected = {{"a", 3, 3, Type::Code},   {"b", 3, 3, Type::Code},
                                        {"c", 6, 3, Type::Code},   {"d", 6, 3, Type::Code},
                                        {"f", 9, 3, Type::Code},   {"g", 9, 3, Type::Code},
                                        {"e", 0, 2, Type::Object},  {"h", 2, 0, Type::Object}};
  std::map<std::string, pepp::core::symbol::Entry *> symbols;
  for (const auto &line : lines)
    if (auto sym = line->typed_attribute<SymbolDeclaration>(); sym) symbols[std::string(sym->entry->name)] = sym->entry;
  REQUIRE(symbols.size() == expected.size());
  for (const auto &e : expected) {
    CAPTURE(e.name);
    const auto &value = *symbols.at(e.name)->value;
    CHECK(value.value()() == e.address);
    CHECK(value.size() == e.size);
    CHECK(value.type() == e.type);
  }
  CHECK(dynamic_cast<pepp::core::symbol::AliasValue *>(symbols.at("c")->value.get()));
  CHECK(!dynamic_cast<pepp::core::symbol::AliasValue *>(symbols.at("d")->value.get()));
}
