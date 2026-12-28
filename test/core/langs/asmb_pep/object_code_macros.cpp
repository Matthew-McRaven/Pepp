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
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"

namespace {
using asmb_test::parse;
// First line is empty!!
static const auto ex1 = R"(
.macro HELLO amt
.BLOCK \amt
.ENDM
.macro MyWord amt
.WORD \amt
.ENDM
.macro MyByte amt
.BYTE \amt
.ENDM
.SECTION ".text", "rwx"
LDWA 10,d
.SECTION ".data", "rw"
HELLO 30
MyWord 10
.SECTION ".text", "rwx"
BR 0
.SECTION "memvec", "rw"
MyByte 1
MyByte 0
)";
} // namespace

TEST_CASE("Pepp macro ASM object code address assignment",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("No ORG") {
    const auto results = parse<Parser>(ctx, ex1);
    REQUIRE(results.size() == 14);
    pepp::tc::DiagnosticTable diag;
    auto code = pepp::tc::asmb::flatten_macros(ctx, results);
    auto result = pepp::tc::asmb_pep::split_to_sections(diag, code, *ctx.symbol_table());
    CHECK(diag.count() == 0);
    auto &sections = result.grouped_ir;
    auto addresses = pepp::tc::asmb_pep::assign_addresses(diag, sections);
    CHECK(sections.size() == 3);

    CHECK(sections[0].first.name == ".text");
    CHECK(sections[0].second.size() == 5);
    auto s0 = sections[0].second;
    CHECK(addresses.find(&*s0[0]) == addresses.end());
    CHECK(addresses.find(&*s0[1]) == addresses.end());
    CHECK(addresses.at(&*s0[2]).address == 0);
    CHECK(addresses.find(&*s0[3]) == addresses.end());
    CHECK(addresses.at(&*s0[4]).address == 3);
    CHECK(sections[1].first.name == ".data");
    CHECK(sections[1].second.size() == 3);
    auto s1 = sections[1].second;
    CHECK(addresses.find(&*s1[0]) == addresses.end());
    CHECK(addresses.at(&*s1[1]).address == 0);
    CHECK(addresses.at(&*s1[2]).address == 30);
    CHECK(sections[2].first.name == "memvec");
    CHECK(sections[2].second.size() == 3);
    auto s2 = sections[2].second;
    CHECK(addresses.find(&*s2[0]) == addresses.end());
    CHECK(addresses.at(&*s2[1]).address == 0);
    CHECK(addresses.at(&*s2[2]).address == 1);
  }
  SECTION("Symbol on a macro instantiation") {
    // The symbol is declared on its own line before the body, even if the body's first line has a symbol.
    for (const auto *body : {".byte 17", "bye: .byte 17"}) {
      CAPTURE(body);
      pepp::tc::asmb::Context local_ctx;
      const auto macros = local_ctx.macros();
      auto md = std::make_shared<MacroDefinition>();
      md->name = "test";
      md->body = body;
      CHECK(macros->insert(md));
      const auto lines = parse<Parser>(local_ctx, "hi:test");
      REQUIRE(lines.size() == 1);
      CHECK(lines[0]->has_attribute<SymbolDeclaration>());
      const auto code = pepp::tc::asmb::flatten_macros(local_ctx, lines);
      REQUIRE(code.size() == 2);
      auto symbol = dynamic_cast<pepp::tc::SymbolLine *>(code[0]);
      REQUIRE(symbol);
      CHECK(symbol->symbol.entry->name == "hi");
      CHECK(dynamic_cast<pepp::tc::LiteralDirective *>(code[1]));
    }
  }
}
