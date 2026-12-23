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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_ssa/transforms/global_value_numbering.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL global value numbering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  const auto rewrite = [](std::string_view text) { return run_pass(text, pepp::tc::Pass::GlobalValueNumbering); };
  // Fails the test unless global_code_motion() restores SSA dominance to the text.
  const auto check_repairs_dominance = [](std::string_view text) {
    CHECK_NOTHROW(run_pass(text, pepp::tc::Pass::GlobalCodeMotion,
                           {pepp::tc::Pass::BuildSSA, pepp::tc::Pass::GlobalValueNumbering}));
  };

  // ^right precedes ^left in reverse postorder, so ^left's repeated computations merge into ^right's. %d.1 receives the
  // same arguments as %d, and the back edge swaps %l and %l.1. Folding the switch and the brif on 65536 leaves ^other
  // unreachable.
  const auto record = rewrite(R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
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
)");
  CHECK(*record.text == R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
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
  jump ^eight

^eight:
  %w = copy 65536 : (i32) -> i32
  jump ^wide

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
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsMerged) == 4);
  CHECK(counter_value(record, GlobalValueNumberingCounter::CopiesReplaced) == 4);
  CHECK(counter_value(record, GlobalValueNumberingCounter::BlockParamsReplaced) == 4);
  CHECK(counter_value(record, GlobalValueNumberingCounter::JumpsFolded) == 2);

  check_repairs_dominance(*record.text);

  // %six folds only after %three does. %q divides by zero and %u reads undef, so the store of each keeps its operand.
  // The pass merges %s with %m after rewriting it as an add, and simplifies %t after reassociating it. The brif folds,
  // leaving ^no unreachable. %i merged into %j of ^no, so %j moves to ^start. %v reads undef, so %z still reads %v.
  const auto folding_record = rewrite(R"(define @g(%p: i16, %x: i16) -> i16 {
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
  %v = add undef, 1 : (i16, i16) -> i16
  %z = add %v, 2 : (i16, i16) -> i16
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
  %i = add %x, 100 : (i16, i16) -> i16
  ret %i

^no:
  %j = add %x, 100 : (i16, i16) -> i16
  ret %j
}
)");
  CHECK(*folding_record.text == R"(define @g(%p: i16, %x: i16) -> i16 {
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
  %v = add undef, 1 : (i16, i16) -> i16
  %z = add %v, 2 : (i16, i16) -> i16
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
  %j = add %x, 100 : (i16, i16) -> i16
  jump ^yes

^yes:
  %i = add %x, 100 : (i16, i16) -> i16
  ret %j

^no:
  ret %j
}
)");
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsFolded) == 3);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsSimplified) == 3);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::InstructionsReassociated) == 3);
  CHECK(counter_value(folding_record, GlobalValueNumberingCounter::JumpsFolded) == 1);

  check_repairs_dominance(*folding_record.text);

  // QBE's gvn2. Both inner branches fold, since %c is nonzero in ^yes and zero in ^no.
  const auto gvn2_record = rewrite(R"(define @gvn2(%c: i32) -> i32 {
^start:
  brif %c, ^yes, ^no

^yes:
  %c0 = cmp.ne %c, 0 : (i32, i32) -> i32
  brif %c0, ^yesyes, ^yesno

^yesyes:
  jump ^end(1)

^yesno:
  jump ^end(111)

^no:
  %c1 = cmp.ne %c, 0 : (i32, i32) -> i32
  brif %c1, ^noyes, ^nono

^noyes:
  jump ^end(222)

^nono:
  jump ^end(0)

^end(%rc: i32):
  ret %rc
}
)");
  CHECK(*gvn2_record.text == R"(define @gvn2(%c: i32) -> i32 {
^start:
  brif %c, ^yes, ^no

^yes:
  %c0 = cmp.ne %c, 0 : (i32, i32) -> i32
  jump ^yesyes

^yesyes:
  jump ^end(1)

^yesno:
  jump ^end(111)

^no:
  %c1 = cmp.ne 0, 0 : (i32, i32) -> i32
  jump ^nono

^noyes:
  jump ^end(222)

^nono:
  jump ^end(0)

^end(%rc: i32):
  ret %rc
}
)");
  CHECK(counter_value(gvn2_record, GlobalValueNumberingCounter::JumpsFolded) == 2);
  CHECK(counter_value(gvn2_record, GlobalValueNumberingCounter::EqualitiesPropagated) == 1);

  // Facts reach ^five (%x and %c), ^seven (%y), and ^zero and ^nonzero (%z, through a cmp with 0). ^join and ^done get
  // none, since each has several incoming edges.
  const auto facts_record = rewrite(R"(define @h(%x: i16, %y: i16, %z: i16, %w: i16, %p: i16) -> i16 {
^start:
  %c = cmp.eq %x, 5 : (i16, i16) -> i16
  brif %c, ^five, ^other

^five:
  %a = add %x, %c : (i16, i16) -> i16
  store %a, %p : (i16, i16) -> ()
  jump ^join

^other:
  switch %y, ^default, [7: ^seven]

^seven:
  %b = mul %y, %y : (i16, i16) -> i16
  store %b, %p : (i16, i16) -> ()
  jump ^join

^default:
  %n = cmp.eq %z, 0 : (i16, i16) -> i16
  brif %n, ^zero, ^nonzero

^zero:
  store %z, %p : (i16, i16) -> ()
  brif %w, ^done, ^join

^nonzero:
  brif %z, ^join, ^done

^join:
  store %w, %p : (i16, i16) -> ()
  ret %c

^done:
  ret %w
}
)");
  CHECK(*facts_record.text == R"(define @h(%x: i16, %y: i16, %z: i16, %w: i16, %p: i16) -> i16 {
^start:
  %c = cmp.eq %x, 5 : (i16, i16) -> i16
  brif %c, ^five, ^other

^five:
  %a = add 5, 1 : (i16, i16) -> i16
  store 6, %p : (i16, i16) -> ()
  jump ^join

^other:
  switch %y, ^default, [7: ^seven]

^seven:
  %b = mul 7, 7 : (i16, i16) -> i16
  store 49, %p : (i16, i16) -> ()
  jump ^join

^default:
  %n = cmp.eq %z, 0 : (i16, i16) -> i16
  brif %n, ^zero, ^nonzero

^zero:
  store 0, %p : (i16, i16) -> ()
  brif %w, ^done, ^join

^nonzero:
  jump ^join

^join:
  store %w, %p : (i16, i16) -> ()
  ret %c

^done:
  ret %w
}
)");
  CHECK(counter_value(facts_record, GlobalValueNumberingCounter::InstructionsFolded) == 2);
  CHECK(counter_value(facts_record, GlobalValueNumberingCounter::JumpsFolded) == 1);
  CHECK(counter_value(facts_record, GlobalValueNumberingCounter::EqualitiesPropagated) == 5);

  check_repairs_dominance(*facts_record.text);

  // %a, %b and %c equal their operands. %s is too wide for %d, and %e has a wider class than %u.
  const auto widths_record = rewrite(R"(define @k(%p: i16) -> i32 {
^start:
  %u = load.u8 %p : (i16) -> i16
  %s = load.s8 %p : (i16) -> i16
  %a = ext.u8 %u : (i16) -> i16
  %b = ext.s8 %s : (i16) -> i16
  %c = and %u, 255 : (i16, i16) -> i16
  %d = ext.u8 %s : (i16) -> i16
  %e = ext.u16 %u : (i16) -> i32
  store %a, %p : (i16, i16) -> ()
  store %b, %p : (i16, i16) -> ()
  store %c, %p : (i16, i16) -> ()
  store %d, %p : (i16, i16) -> ()
  ret %e
}
)");
  CHECK(*widths_record.text == R"(define @k(%p: i16) -> i32 {
^start:
  %u = load.u8 %p : (i16) -> i16
  %s = load.s8 %p : (i16) -> i16
  %a = ext.u8 %u : (i16) -> i16
  %b = ext.s8 %s : (i16) -> i16
  %c = and %u, 255 : (i16, i16) -> i16
  %d = ext.u8 %s : (i16) -> i16
  %e = ext.u16 %u : (i16) -> i32
  store %u, %p : (i16, i16) -> ()
  store %s, %p : (i16, i16) -> ()
  store %u, %p : (i16, i16) -> ()
  store %d, %p : (i16, i16) -> ()
  ret %e
}
)");
  CHECK(counter_value(widths_record, GlobalValueNumberingCounter::InstructionsSimplified) == 3);
}
