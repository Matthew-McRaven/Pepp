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
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"

namespace {
using asmb_test::parse;
} // namespace

TEST_CASE("Pepp ASM symbol on a macro instantiation",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  using namespace pepp::tc;
  // The symbol is declared on its own line before the body, even if the body's first line has a symbol.
  for (const auto *body : {".byte 17", "bye: .byte 17"}) {
    CAPTURE(body);
    pepp::tc::asmb::Context ctx;
    auto md = std::make_shared<MacroDefinition>();
    md->name = "test";
    md->body = body;
    CHECK(ctx.macros().insert(md));
    const auto lines = parse<Parser>(ctx, "hi:test");
    REQUIRE(lines.size() == 1);
    CHECK(lines[0]->has_attribute<SymbolDeclaration>());
    const auto code = pepp::tc::asmb::flatten_macros(ctx, lines);
    REQUIRE(code.size() == 2);
    auto symbol = dynamic_cast<pepp::tc::SymbolLine *>(code[0]);
    REQUIRE(symbol);
    CHECK(symbol->symbol.entry->name == "hi");
    CHECK(dynamic_cast<pepp::tc::LiteralDirective *>(code[1]));
  }
}
