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
  // TmpID 0 is unused, and %n, %i, %s, %d, %a and %r follow.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%n: i16) -> i16 {
^start:
  %i = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^loop
^loop:
  %d = add %i, %n : (i16, i16) -> i16
  %s = add %s, %d : (i16, i16) -> i16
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
  // The sum and the call's argument get A.
  CHECK(assignment.registers[3] == backend::pep10::register_a);
  CHECK(assignment.registers[5] == backend::pep10::register_a);
  // The cost prices the SUBSP and ADDSP that the code also has, since %i stays in memory.
  u32 bytes = 0;
  for (const MachineIR *line : ctx.lines()) bytes += static_cast<u32>(line->object_size(0).value_or(0));
  CHECK(assignment.cost == static_cast<float>(bytes));
}
