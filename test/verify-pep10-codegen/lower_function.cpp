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

#include "selector_fixture.hpp"

TEST_CASE("Pep/10 function lowering", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // TmpID 0 is unused, and %n, %i, %s, %a and %r follow.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(form tac
define @f(%n: i16) -> i16 {
^start:
  %i = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^loop
^loop:
  %s = add %s, %n : (i16, i16) -> i16
  %i = add %i, 1 : (i16, i16) -> i16
  brif cmp.slt %i, %n : (i16, i16), ^loop, ^done
^done:
  %a = add %s, 1 : (i16, i16) -> i16
  %r = call @f(%a) : (i16) -> i16
  ret %r
}
)",
                                           module, sources);
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  backend::pep10::define_symbols(ctx, module);
  const ralloc::RegisterAssignment assignment = backend::pep10::lower_function(fn, module, streamer);
  // %i gets X, and %s and the call's argument %a get A. %n stays in memory, since the loop only reads it.
  CHECK(assignment.registers[1] == ralloc::RegisterID{});
  CHECK(assignment.registers[2] == backend::pep10::register_x);
  CHECK(assignment.registers[3] == backend::pep10::register_a);
  CHECK(assignment.registers[4] == backend::pep10::register_a);
  // The bytes of ^loop follow the second label, and count ten times. The cost prices a SUBSP and an ADDSP, which the
  // code has too, since %n has a slot.
  u32 cost = 0, labels = 0;
  for (const MachineIR *line : ctx.lines()) {
    if (line->type() == SymbolLine::TYPE) ++labels;
    cost += static_cast<u32>(line->object_size(0).value_or(0)) * (labels == 2 ? 10 : 1);
  }
  CHECK(assignment.cost == static_cast<float>(cost));
  CHECK(assignment.optimal);
}

TEST_CASE("Pep/10 stack frame limit", "[scope:core][scope:core.compile][kind:int][arch:pep10][!throws]") {
  // The 2-byte return address and the 4-byte %wide bring the frame to 65536 bytes.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%wide: i32) {
^start:
  %slot = alloc 65530 {align = 2} : (i16) -> i16
  ret
}
)",
                                           module, sources);
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  backend::pep10::define_symbols(ctx, module);
  CHECK_THROWS_WITH(backend::pep10::lower_function(fn, module, streamer),
                    "@f: stack frame size (65536) exceeds limit (65535)");
}
