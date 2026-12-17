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
#include "core/langs/asmb_pep/codegen.hpp"
#include "core/langs/asmb_pep/ir_visitor.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "toolchain/link/mmio.hpp"

namespace {
static auto data = [](std::string_view str) { return pepp::tc::support::SeekableData{str}; };
// First line is empty!!
static const auto ex1 = R"(
.SECTION ".text", "rwx"
LDWA 10,d
BR 0
.SECTION ".data", "rw"
.block 30
.SECTION "memvec", "rw"
.word 10
.BYTE 0
.BYTE 0
)";
} // namespace

TEST_CASE("Pepp ASM object code output",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Lexer = pepp::tc::lex::PepLexer;
  using Parser = pepp::tc::parser::PepParser;
  using SymbolTable = pepp::core::symbol::LeafTable;
  using namespace pepp::tc;
  using MR = pepp::tc::MacroRegistry;
  pepp::tc::AsmbContext ctx;

  pepp::tc::DiagnosticTable diag;
  auto p = Parser(ctx, data(ex1), std::make_shared<MR>());
  auto full_ir = p.parse(diag);
  CHECK(diag.count() == 0);
  auto code = pepp::tc::parser::flatten_macros(ctx, full_ir);
  auto sectioned_ir = pepp::tc::pepp_split_to_sections(diag, code, *ctx.symbol_table());
  CHECK(diag.count() == 0);
  auto &sections = sectioned_ir.grouped_ir;
  CHECK(sections.size() == 3);
  auto addresses = pepp::tc::pepp_assign_addresses(diag, sections);
  auto object_code = pepp_to_object_code(diag, addresses, sections, *ctx.symbol_table());
  CHECK(object_code.section_slices.size() == 3);
  const auto bytes_of = [&](size_t it) {
    const auto &slice = object_code.section_slices.at(it);
    return slice.get(0, slice.size());
  };
  auto s0 = bytes_of(0);
  CHECK(s0.size() == 6);
  CHECK(std::vector<u8>(s0.begin(), s0.end()) ==
        std::vector<u8>{0xC1, 0x00, 0x0A, 0x24, 0x00, 0x00});
  auto s02 = sections[0].second[2].get();
  auto s03 = sections[0].second[3].get();
  CHECK(object_code.ir_to_object_code.find(s02) != object_code.ir_to_object_code.end());
  CHECK(object_code.ir_to_object_code.find(s03) != object_code.ir_to_object_code.end());
  CHECK(object_code.ir_to_object_code.at(s02).size() == 3);
  CHECK(object_code.ir_to_object_code.at(s03).size() == 3);
  auto s1 = bytes_of(1);
  CHECK(s1.size() == 30);
  CHECK(s1[0] == 0);
  CHECK(object_code.ir_to_object_code.at(sections[1].second[1].get()).size() == 30);
  CHECK(std::equal(s1.begin() + 1, s1.end(), s1.begin()));
  auto s2 = bytes_of(2);
  CHECK(s2.size() == 4);
  CHECK(std::vector<u8>(s2.begin(), s2.end()) == std::vector<u8>{0x00, 0x0A, 0x00, 0x00});
}
