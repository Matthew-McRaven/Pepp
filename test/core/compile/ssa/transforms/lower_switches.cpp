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

#include "core/compile/ir_ssa/transforms/lower_switches.hpp"
#include <catch/catch.hpp>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL switch lowering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // The switch in ^start fills 4 of 11 values once its default case is gone, so it becomes a chain. The switch in
  // ^dense fills 4 of 10, since 65534 is -2 as an i16, and stays. The switch in ^wide becomes a chain only because it
  // is wide. The switch in @g splits into a table for 0 to 3, one for 500 to 504, and two comparisons.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_module(R"(define @f(%x: i16, %w: i32) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
  switch %x, ^dense, [1: ^one, 2: ^two, 1000: ^dense, 3: ^one, 11: ^two]

^one:
  %r = add %r, 1 : (i16, i16) -> i16
  jump ^dense

^two:
  %r = add %r, 2 : (i16, i16) -> i16
  jump ^dense

^dense:
  switch %x, ^wide, [-1: ^four, 65534: ^eight, 1: ^four, 7: ^eight]

^four:
  %r = add %r, 4 : (i16, i16) -> i16
  jump ^wide

^eight:
  %r = add %r, 8 : (i16, i16) -> i16
  jump ^wide

^wide:
  switch %w, ^none, [65536: ^sixteen, 65537: ^sixteen, 65538: ^sixteen, 65539: ^sixteen]

^sixteen:
  %r = add %r, 16 : (i16, i16) -> i16
  jump ^none

^none:
  switch %x, ^end, [1: ^end, 2: ^end]

^end:
  ret %r
}
define @g(%x: i16) -> i16 {
^start:
  switch %x, ^none, [501: ^a, 2: ^b, 1000: ^c, 0: ^a, 503: ^c, 65436: ^d, 3: ^a, 500: ^b, 1: ^c, 504: ^d]

^a:
  ret 1

^b:
  ret 2

^c:
  ret 3

^d:
  ret 4

^none:
  ret 5
}
define @main() -> i16 {
^start:
  %a = call @f(11, 65538) : (i16, i32) -> i16
  %b = call @f(-2, 5) : (i16, i32) -> i16
  %h = mul %a, 100 : (i16, i16) -> i16
  %s = add %h, %b : (i16, i16) -> i16
  %c = call @g(2) : (i16) -> i16
  %s = add %s, %c : (i16, i16) -> i16
  %d = call @g(503) : (i16) -> i16
  %s = add %s, %d : (i16, i16) -> i16
  %e = call @g(502) : (i16) -> i16
  %s = add %s, %e : (i16, i16) -> i16
  %i = call @g(-100) : (i16) -> i16
  %s = add %s, %i : (i16, i16) -> i16
  %j = call @g(7) : (i16) -> i16
  %s = add %s, %j : (i16, i16) -> i16
  ret %s
}
)",
               module, sources);
  CHECK(run(module, "main").value().value == 1827);

  module.form = IlForm::TAC;
  for (const auto &fn : module.functions) {
    lower_switches(*fn);
    CHECK(verify(*fn, module).empty());
    CHECK(verify_tac(*fn, module).empty());
  }
  CHECK(run(module, "main").value().value == 1827);
  CHECK(to_string(*module.functions[0], module, sources) == R"(define @f(%x: i16, %w: i32) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
  brif cmp.eq %x, 1 : (i16, i16), ^one, ^start.1

^one:
  %r = add %r, 1 : (i16, i16) -> i16
  jump ^dense

^two:
  %r = add %r, 2 : (i16, i16) -> i16
  jump ^dense

^dense:
  switch %x, ^wide, [65534: ^eight, -1: ^four, 1: ^four, 7: ^eight]

^four:
  %r = add %r, 4 : (i16, i16) -> i16
  jump ^wide

^eight:
  %r = add %r, 8 : (i16, i16) -> i16
  jump ^wide

^wide:
  brif cmp.eq %w, 65536 : (i32, i32), ^sixteen, ^wide.1

^sixteen:
  %r = add %r, 16 : (i16, i16) -> i16
  jump ^none

^none:
  jump ^end

^end:
  ret %r

^start.1:
  brif cmp.eq %x, 2 : (i16, i16), ^two, ^start.2

^start.2:
  brif cmp.eq %x, 3 : (i16, i16), ^one, ^start.3

^start.3:
  brif cmp.eq %x, 11 : (i16, i16), ^two, ^dense

^wide.1:
  brif cmp.eq %w, 65537 : (i32, i32), ^sixteen, ^wide.2

^wide.2:
  brif cmp.eq %w, 65538 : (i32, i32), ^sixteen, ^wide.3

^wide.3:
  brif cmp.eq %w, 65539 : (i32, i32), ^sixteen, ^none
}
)");
  CHECK(to_string(*module.functions[1], module, sources) == R"(define @g(%x: i16) -> i16 {
^start:
  switch %x, ^start.1, [0: ^a, 1: ^c, 2: ^b, 3: ^a]

^a:
  ret 1

^b:
  ret 2

^c:
  ret 3

^d:
  ret 4

^none:
  ret 5

^start.1:
  switch %x, ^start.2, [500: ^b, 501: ^a, 503: ^c, 504: ^d]

^start.2:
  brif cmp.eq %x, 1000 : (i16, i16), ^c, ^start.3

^start.3:
  brif cmp.eq %x, 65436 : (i16, i16), ^d, ^none
}
)");
}
