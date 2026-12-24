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
#include "core/compile/ir_machine/machine_cfg.hpp"
#include <algorithm>
#include <catch.hpp>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/pep_control_flow.hpp"

TEST_CASE("Control-flow graph of a hand-written program", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using namespace pepp::tc;
  AsmbContext ctx;
  DiagnosticTable diag;
  auto p = parser::PepParser(ctx, support::SeekableData{R"(main:    CALL sub,i
         BRLT tbl,x
         BR msg,x
tbl:     .WORD case0
;The table goes on.
         .WORD case1
msg:     .WORD sub
         .ASCII "hi"
case0:   LDWA done+2,i
         BREQ case0,i
case1:   BR done,i
sub:     ASLA
         RET
done:    ASRA
         .WORD 5
         BR tbl2,x
tbl2:    .WORD again
again:   LDWA tbl2,i
)"});
  const auto program = parser::flatten_macros(ctx, p.parse(diag));
  REQUIRE(diag.count() == 0);
  const auto cfg = MachineCFG::from_lines<PepControlFlow>(program);

  struct Block {
    MachineBlock block;
    std::vector<u32> successors, predecessors;
  };
  const std::vector<Block> expected{
      {.block = {.lines = {0, 1}, .has_unknown_predecessors = true}, .successors = {1, 2, 3}, .predecessors = {}},
      // The string ends msg's run of .WORD lines, so msg might not be a table.
      {.block = {.lines = {2, 2}, .has_unknown_successors = true}, .successors = {}, .predecessors = {0}},
      {.block = {.lines = {8, 9}}, .successors = {2, 3}, .predecessors = {0, 2}},
      {.block = {.lines = {10, 10}}, .successors = {5}, .predecessors = {0, 2}},
      {.block = {.lines = {11, 12}, .has_unknown_predecessors = true}, .successors = {}, .predecessors = {}},
      {.block = {.lines = {13, 13}, .has_unknown_predecessors = true, .has_unknown_successors = true},
       .successors = {},
       .predecessors = {3}},
      {.block = {.lines = {15, 15}}, .successors = {7}, .predecessors = {}},
      {.block = {.lines = {17, 17}, .has_unknown_predecessors = true, .has_unknown_successors = true},
       .successors = {},
       .predecessors = {6}},
  };
  REQUIRE(cfg.blocks().size() == expected.size());
  for (u32 i = 0; i < expected.size(); ++i) {
    CAPTURE(i);
    const auto &[want, successors, predecessors] = expected[i];
    const MachineBlock &block = cfg.blocks()[i];
    CHECK(block.lines == want.lines);
    CHECK(block.has_unknown_predecessors == want.has_unknown_predecessors);
    CHECK(block.has_unknown_successors == want.has_unknown_successors);
    CHECK(std::ranges::equal(cfg.successors(i), successors));
    CHECK(std::ranges::equal(cfg.predecessors(i), predecessors));
  }
  const auto label = [&](std::string_view name) { return ctx.symbol_table()->get(name).value().get(); };
  CHECK(cfg.find_block(label("again")) == 7u);
  CHECK_FALSE(cfg.find_block(label("tbl")).has_value());
}
