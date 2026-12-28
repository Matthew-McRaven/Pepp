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
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/parser_error.hpp"
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
} // namespace

TEST_CASE("Pepp ASM parser", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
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
  SECTION("Empty lines") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("   \n   "));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(dynamic_cast<EmptyLine *>(results[0]));
    CHECK(dynamic_cast<EmptyLine *>(results[1]));
  }
  SECTION("Monadic instructions") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("NOTA"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "NOTA");
  }
  SECTION("Monadic instructions declaring symbols") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("symb: NOTA"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "NOTA");
    auto attr = r0->attribute(SymbolDeclaration::TYPE);
    REQUIRE(attr);
    auto sym = (SymbolDeclaration *)attr;
    CHECK(sym->entry->name == "symb");
    CHECK(sym->entry->is_singly_defined());
  }
  SECTION("Symbol too long") {
    const auto message = asmb::to_string(asmb::NullaryError::SymbolDeclaration_TooLong);
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("\n abcdefghij: .EQUATE 10"));
    auto results = p.parse(diag);
    REQUIRE(diag.count() == 1);
    CHECK(diag.count(Severity::Fatal) == 0);
    CHECK(diag.begin()->second.message == message);
    REQUIRE(results.size() == 2);
    CHECK(dynamic_cast<DotEquate *>(results[1]));

    // A warning must not reject a macro that shares its name with an instruction.
    pepp::tc::AsmbContext expansion_ctx;
    const auto mr = expansion_ctx.macros();
    mr->insert(std::make_shared<MacroDefinition>(MacroDefinition{"NOTA", {{.name = "x"}}, "abcdefghij: .byte \\x\n"}));
    pepp::tc::DiagnosticTable expanded;
    // `ctx` already defines `abcdefghij`, which the expansion declares.
    auto shared = Parser(expansion_ctx, data("NOTA 5")).parse(expanded);
    REQUIRE(expanded.count() == 1);
    CHECK(expanded.begin()->second.message == message);
    REQUIRE(shared.size() == 1);
    CHECK(dynamic_cast<MacroInstantiation *>(shared[0]));
  }
  SECTION("Dyadic instructions") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("ADDA 10,i"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "ADDA");
    CHECK(r0->instruction.mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(r0->instruction.operand));
  }
  SECTION("Dyadic instructions with optional addressing modes") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("BR 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "BR");
    CHECK(r0->instruction.mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(r0->instruction.operand));
  }
  SECTION("Expression operands") {
    pepp::tc::DiagnosticTable diag;
    auto p =
        Parser(ctx, data("LDWA 5 - 3,i\nLDWA -3,i\nLDWA 0x10,i\nLDWA (7),i\nLDWA sym + 1,d\nLDWA -0x10,i\nLDWA - 3,i"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 7);
    const auto arg = [&](size_t index) {
      auto line = dynamic_cast<PepInstructionLine *>(results[index]);
      REQUIRE(line);
      return line->instruction.operand;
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
    auto p = Parser(ctx, data("k: .EQUATE 2\nx: LDWA 10,i\nBR x + k * 3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 3);
    auto code = pepp::tc::parser::flatten_macros(ctx, results);
    auto split = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
    (void)pepp::tc::pepp_assign_addresses(diag, split.grouped_ir); // Gives x its address and k its value.
    const auto line = dynamic_cast<PepInstructionLine *>(results[2]);
    REQUIRE(line);
    const auto *expression = std::get_if<pepp::tc::Expression>(&line->instruction.operand);
    REQUIRE(expression);
    // x is at 0, so x + 2 * 3 is 6.
    CHECK(evaluate(line->instruction.operand, *ctx.symbol_table()).value().bits == 6);
    // x is relocatable and must not be constant folded.
    const auto folded =
        pepp::tc::expr::fold_constants(*expression->tree, expression->default_type,
                                       pepp::tc::constants_of(*ctx.symbol_table(), expression->default_type));
    CHECK(pepp::tc::expr::to_postfix(folded) == "x 6 +");
  }
  SECTION("Dyadic instructions with large argument") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("BR 0xffff"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "BR");
    CHECK(r0->instruction.mode == pep::AddrMode::I);
    CHECK(std::holds_alternative<pepp::tc::Immediate>(r0->instruction.operand));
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
    auto p = Parser(symbolic_ctx, data(source), pep::pep10::dialect(), file);
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 8);
    // parse_statement() sets the location of empty, comment, and other lines in separate branches.
    for (const auto &line : results) CHECK(line->location.file == file);
    CHECK(dynamic_cast<DotLiteral *>(results[5]));
    auto r0 = dynamic_cast<PepInstructionLine *>(results[0]);
    REQUIRE(r0);
    CHECK(r0->instruction.row->mnemonic == "BR");
    CHECK(r0->instruction.mode == pep::AddrMode::X);
    CHECK(std::holds_alternative<pepp::tc::SymbolReference>(r0->instruction.operand));
  }
}

TEST_CASE("Pepp ASM parser dot commands",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::parser::PepParser;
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
      CHECK(casted->which == DotAlign::Which::ByteCount);
    }
    {
      pepp::tc::DiagnosticTable diag;
      auto p = Parser(ctx, data("s: .ALIGN 4"));
      auto results = p.parse(diag);
      CHECK(diag.count() == 0);
      REQUIRE(results.size() == 1);
      auto casted = dynamic_cast<DotAlign *>(results[0]);
      CHECK(casted);
      CHECK(casted->which == DotAlign::Which::ByteCount);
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

  SECTION(".BLOCK") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BLOCK 7"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotBlock *>(results[0]));
  }

  SECTION(".BYTE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 255"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }

  SECTION(".BYTE0") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".BYTE 0"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
  }

  SECTION(".EQUATE") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("s: .EQUATE 10"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotEquate *>(results[0]));
  }
  SECTION(".EQUATE may be used in a later .EQUATE's expression") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("a: .EQUATE 2\nb: .EQUATE a * 3 + 1\nc: .EQUATE b"));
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
    auto p = Parser(ctx, data(".EXPORT charIn"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotAnnotate *>(results[0]));
  }

  SECTION(".END") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".END ;done"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    auto end = dynamic_cast<DotAnnotate *>(results[0]);
    REQUIRE(end);
    CHECK(end->which == DotAnnotate::Which::END);
  }

  SECTION(".INPUT") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".INPUT charIn"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotAnnotate *>(results[0]));
  }

  SECTION(".ORG") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".ORG 0xfeed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotOrg *>(results[0]));
  }

  SECTION(".OUTPUT") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".OUTPUT charOut"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotAnnotate *>(results[0]));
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
  }
  SECTION(".SCALL") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".SCALL feed"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 1);
    CHECK(dynamic_cast<DotAnnotate *>(results[0]));
  }

  SECTION(".WORD") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data(".WORD 0xFFFF\n.WORD arr+4"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    REQUIRE(results.size() == 2);
    CHECK(dynamic_cast<DotLiteral *>(results[0]));
    CHECK(dynamic_cast<DotLiteral *>(results[1]));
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
  auto p = Parser(ctx, data(source));
  auto lines = p.parse(diag);
  CHECK(diag.count() == 0);
  REQUIRE(lines.size() == 17);

  const auto symbol_line = [&](size_t index, const char *name) {
    auto line = dynamic_cast<SymbolLine *>(lines[index]);
    REQUIRE(line);
    CHECK(line->symbol.entry->name == name);
    return line;
  };
  CHECK(symbol_line(2, "a")->typed_attribute<Comment>());
  CHECK(!symbol_line(3, "b")->typed_attribute<Comment>());
  CHECK(dynamic_cast<CommentLine *>(lines[4]));
  CHECK(dynamic_cast<EmptyLine *>(lines[5]));
  symbol_line(7, "c");
  CHECK(dynamic_cast<PepInstructionLine *>(lines[8]));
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
