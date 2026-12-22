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

#include "core/compile/ir_ssa/transforms/global_value_numbering.hpp"
#include <catch/catch.hpp>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/transforms/global_code_motion.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL global value numbering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  // ^right precedes ^left in reverse postorder, so ^left's repeated computations merge into ^right's. %d.1 receives the
  // same arguments as %d, and the back edge swaps %l and %l.1.
  Function &fn = parse_function(R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
^start:
  %k = copy 8 : (i16) -> i16
  %k.1 = copy %k : (i16) -> i16
  %u = copy undef : (i16) -> i16
  %v = load %p {volatile} : (i16) -> i16
  %v.1 = load %p {volatile} : (i16) -> i16
  brif %c, ^left, ^right

^left:
  %a = add %p, 4 {loc = ["f.c", 1, 1]} : (i16, i16) -> i16
  %m = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %q = div %m, %k.1 : (i16, i16) -> i16
  %e = cmp.eq %x, %y : (i16, i16) -> i16
  store %q, %a : (i16, i16) -> ()
  jump ^join(%a, %e, undef)

^right:
  %b = add %p, 4 {loc = ["f.c", 3, 1]} : (i16, i16) -> i16
  %n = add %y, %x {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %r = div %n, 8 : (i16, i16) -> i16
  %g = cmp.eq %y, %x : (i16, i16) -> i16
  store %r, %b : (i16, i16) -> ()
  jump ^join(%b, %g, undef)

^join(%addr: i16, %flag: i16, %z: i16):
  %sw = copy %k : (i16) -> i16
  jump ^loop(%k.1, 0, %x, %y, %x, %x)

^loop(%inv: i16, %i: i16, %l: i16, %l.1: i16, %d: i16, %d.1: i16):
  %i.1 = add %i, %inv : (i16, i16) -> i16
  %more = cmp.slt %i.1, %addr : (i16, i16) -> i16
  brif %more, ^loop(%inv, %i.1, %l.1, %l, %i.1, %i.1), ^done

^done:
  switch %sw, ^other, [8: ^eight]

^eight:
  %w = copy 65536 : (i32) -> i32
  brif %w, ^wide, ^other

^wide:
  ret %u

^other:
  brif %flag, ^two(%d.1), ^two(%y)

^two(%o: i16):
  ret %o

^dead:
  jump ^join(%c, %k.1, %x)
}
)",
                                module, sources);
  PassContext context(sources);
  context.start_pass(pepp::tc::Pass::GlobalValueNumbering);
  global_value_numbering(fn, &context);
  CHECK(verify(fn, module).empty());
  CHECK(to_string(fn, module, sources) == R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
^start:
  %k = copy 8 : (i16) -> i16
  %k.1 = copy 8 : (i16) -> i16
  %u = copy undef : (i16) -> i16
  %v = load %p {volatile} : (i16) -> i16
  %v.1 = load %p {volatile} : (i16) -> i16
  brif %c, ^left, ^right

^left:
  %a = add %p, 4 {loc = ["f.c", 1, 1]} : (i16, i16) -> i16
  %m = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %q = div %n, 8 : (i16, i16) -> i16
  %e = cmp.eq %x, %y : (i16, i16) -> i16
  store %r, %b : (i16, i16) -> ()
  jump ^join(%b, %g, undef)

^right:
  %b = add %p, 4 : (i16, i16) -> i16
  %n = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %r = div %n, 8 : (i16, i16) -> i16
  %g = cmp.eq %x, %y : (i16, i16) -> i16
  store %r, %b : (i16, i16) -> ()
  jump ^join(%b, %g, undef)

^join(%addr: i16, %flag: i16, %z: i16):
  %sw = copy 8 : (i16) -> i16
  jump ^loop(8, 0, %x, %y, %x, %x)

^loop(%inv: i16, %i: i16, %l: i16, %l.1: i16, %d: i16, %d.1: i16):
  %i.1 = add %i, 8 : (i16, i16) -> i16
  %more = cmp.slt %i.1, %b : (i16, i16) -> i16
  brif %more, ^loop(8, %i.1, %l.1, %l, %i.1, %i.1), ^done

^done:
  switch %sw, ^other, [8: ^eight]

^eight:
  %w = copy 65536 : (i32) -> i32
  brif 1, ^wide, ^other

^wide:
  ret %u

^other:
  brif %g, ^two(%d), ^two(%y)

^two(%o: i16):
  ret %o

^dead:
  jump ^join(%c, 8, %x)
}
)");
  const auto record = record_pass(context, pepp::tc::Pass::GlobalValueNumbering, module);
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsMerged) == 4);
  CHECK(counter_value(record, GlobalValueNumberingCounter::CopiesReplaced) == 4);
  CHECK(counter_value(record, GlobalValueNumberingCounter::BlockParamsReplaced) == 4);

  global_code_motion(fn);
  CHECK(verify_ssa(fn, module).empty());
}
