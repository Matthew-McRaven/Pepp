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
  global_value_numbering(fn, module.layout, &context);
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

  // %six folds only after %three does. %q divides by zero and %u reads undef, so the store of each keeps its operand.
  // The pass merges %s with %m after rewriting it as an add, and simplifies %t after reassociating it.
  Module folding_module;
  Function &folding_fn = parse_function(R"(define @g(%p: i16, %x: i16) -> i16 {
^start:
  %three = add 1, 2 : (i16, i16) -> i16
  %six = mul %three, 2 : (i16, i16) -> i16
  %a = add %x, 0 : (i16, i16) -> i16
  %b = and %a, %a : (i16, i16) -> i16
  %m = add %x, -1 : (i16, i16) -> i16
  %n = add %x, 65535 : (i16, i16) -> i16
  %q = div 6, 0 : (i16, i16) -> i16
  %u = and undef, undef : (i16, i16) -> i16
  %s = sub %x, 1 : (i16, i16) -> i16
  %o = add %x, 3 : (i16, i16) -> i16
  %r = add %o, 4 : (i16, i16) -> i16
  %t = sub %o, 3 : (i16, i16) -> i16
  %w = and %x, 12 : (i16, i16) -> i16
  %y = and %w, 10 : (i16, i16) -> i16
  %e = cmp.eq %x, %x : (i16, i16) -> i16
  store %six, %p : (i16, i16) -> ()
  store %b, %p : (i16, i16) -> ()
  store %n, %p : (i16, i16) -> ()
  store %q, %p : (i16, i16) -> ()
  store %u, %p : (i16, i16) -> ()
  store %s, %p : (i16, i16) -> ()
  store %r, %p : (i16, i16) -> ()
  store %t, %p : (i16, i16) -> ()
  store %y, %p : (i16, i16) -> ()
  brif %e, ^yes, ^no

^yes:
  ret %six

^no:
  ret %b
}
)",
                                        folding_module, sources);
  PassContext folding_context(sources);
  folding_context.start_pass(pepp::tc::Pass::GlobalValueNumbering);
  global_value_numbering(folding_fn, folding_module.layout, &folding_context);
  CHECK(verify(folding_fn, folding_module).empty());
  CHECK(to_string(folding_fn, folding_module, sources) == R"(define @g(%p: i16, %x: i16) -> i16 {
^start:
  %three = add 1, 2 : (i16, i16) -> i16
  %six = mul 2, 3 : (i16, i16) -> i16
  %a = add %x, 0 : (i16, i16) -> i16
  %b = and %x, %x : (i16, i16) -> i16
  %m = add %x, -1 : (i16, i16) -> i16
  %n = add %x, -1 : (i16, i16) -> i16
  %q = div 6, 0 : (i16, i16) -> i16
  %u = and undef, undef : (i16, i16) -> i16
  %s = add %x, -1 : (i16, i16) -> i16
  %o = add %x, 3 : (i16, i16) -> i16
  %r = add %x, 7 : (i16, i16) -> i16
  %t = add %x, 0 : (i16, i16) -> i16
  %w = and %x, 12 : (i16, i16) -> i16
  %y = and %x, 8 : (i16, i16) -> i16
  %e = cmp.eq %x, %x : (i16, i16) -> i16
  store 6, %p : (i16, i16) -> ()
  store %x, %p : (i16, i16) -> ()
  store %m, %p : (i16, i16) -> ()
  store %q, %p : (i16, i16) -> ()
  store %u, %p : (i16, i16) -> ()
  store %m, %p : (i16, i16) -> ()
  store %r, %p : (i16, i16) -> ()
  store %x, %p : (i16, i16) -> ()
  store %y, %p : (i16, i16) -> ()
  brif 1, ^yes, ^no

^yes:
  ret 6

^no:
  ret %x
}
)");
  const auto folding_record = record_pass(folding_context, pepp::tc::Pass::GlobalValueNumbering, folding_module);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsFolded) == 3);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsSimplified) == 3);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsReassociated) == 3);

  global_code_motion(folding_fn);
  CHECK(verify_ssa(folding_fn, folding_module).empty());
}
