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
#include "core/compile/ir_ssa/transforms/inline_functions.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL inlining of a function called once", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diag;
  parse(diag, module, sources, R"(!pair = {i16, i16}
declare @sink(i16)
@total = global <{i16 0}>

define @main() -> i16 {
^start:
  jump ^loop(0, 0)

^loop(%i: i16, %sum: i16):
  %next = add %i, 1 : (i16, i16) -> i16
  %c = call @clamp(%next) {loc = ["f.c", 9, 5]} : (i16) -> i16
  %total = add %sum, %c : (i16, i16) -> i16
  %more = cmp.slt %next, 20 : (i16, i16) -> i16
  brif %more, ^loop(%next, %total), ^done

^done:
  call @note(%total) : (i16) -> i16
  ret %total
}

define internal @note(%x: i16) -> i16 {
^start:
  store %x, @total : (i16, i16) -> ()
  ret %x
}

define internal @clamp(%x: i16) -> i16 {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  store %x, %slot : (i16, i16) -> ()
  call @sink(%x) {loc = ["f.c", 2, 3]} : (i16) -> ()
  %v = load %slot : (i16) -> i16
  %big = cmp.sgt %v, 10 : (i16, i16) -> i16
  brif %big, ^high, ^low(%v)

^high:
  ret 10

^low(%y: i16):
  ret %y
}

define @a(%x: i16) -> i16 {
^start:
  %r = call @b(%x) : (i16) -> i16
  ret %r
}

define internal @b(%x: i16) -> i16 {
^start:
  %r = call @c(%x) : (i16) -> i16
  ret %r
}

define internal @c(%x: i16) -> i16 {
^start:
  %r = mul %x, 3 : (i16, i16) -> i16
  ret %r
}

define @keep(%n: i16) {
^start:
  call @twice() : () -> ()
  call @twice() : () -> ()
  call @exported() : () -> ()
  call @taken() : () -> ()
  store @taken, @total : (i16, i16) -> ()
  call @wide(%n) : (i16) -> ()
  call @by(%n) : (i16 {byval = !pair}) -> ()
  call @dynamic(%n) : (i16) -> ()
  call @var(%n) : (i16) -> ()
  call @framed() : () -> ()
  ret
}

define internal @twice() { ^start: ret }
define @exported() { ^start: ret }
define internal @taken() { ^start: ret }
define internal @wide(%x: i32) { ^start: ret }
define internal @by(%p: i16 {byval = !pair}) { ^start: ret }
define internal @dynamic(%n: i16) {
^start:
  %p = alloc %n {align = 2} : (i16) -> i16
  ret
}
define internal @var(%n: i16, ...) { ^start: ret }
define internal @framed() {
^start:
  jump ^body

^body:
  %p = alloc 2 {align = 2} : (i16) -> i16
  ret
}
define internal @self() {
^start:
  call @self() : () -> ()
  ret
}
)");
  REQUIRE(diag.count() == 0);

  // Listing ssa as an earlier pass makes run_passes() verify the result as SSA.
  const auto log = run_module_pass(module, sources, Pass::Inline, {Pass::BuildSSA});
  CHECK(to_string(module, sources) == R"(target pep10

!pair = { i16, i16 }

declare @sink(i16)

@total = global <{ i16 0 }>

define @main() -> i16 {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  jump ^loop(0, 0)

^loop(%i: i16, %sum: i16):
  %next = add %i, 1 : (i16, i16) -> i16
  %x = copy %next {loc = ["f.c", 9, 5]} : (i16) -> i16
  store %x, %slot : (i16, i16) -> ()
  call @sink(%x) {loc = ["f.c", 2, 3]} : (i16) -> ()
  %v = load %slot : (i16) -> i16
  %big = cmp.sgt %v, 10 : (i16, i16) -> i16
  brif %big, ^high, ^low(%v)

^high:
  jump ^loop.1(10)

^low(%y: i16):
  jump ^loop.1(%y)

^loop.1(%c: i16):
  %total = add %sum, %c : (i16, i16) -> i16
  %more = cmp.slt %next, 20 : (i16, i16) -> i16
  brif %more, ^loop(%next, %total), ^done

^done:
  %x.1 = copy %total : (i16) -> i16
  store %x.1, @total : (i16, i16) -> ()
  jump ^done.1

^done.1:
  ret %total
}

define @a(%x: i16) -> i16 {
^start:
  %x.1 = copy %x : (i16) -> i16
  %x.2 = copy %x.1 : (i16) -> i16
  %r = mul %x.2, 3 : (i16, i16) -> i16
  jump ^start.1(%r)

^start.1(%r.1: i16):
  jump ^start.2(%r.1)

^start.2(%r.2: i16):
  ret %r.2
}

define @keep(%n: i16) {
^start:
  call @twice() : () -> ()
  call @twice() : () -> ()
  call @exported() : () -> ()
  call @taken() : () -> ()
  store @taken, @total : (i16, i16) -> ()
  call @wide(%n) : (i16) -> ()
  call @by(%n) : (i16 {byval = !pair}) -> ()
  call @dynamic(%n) : (i16) -> ()
  call @var(%n) : (i16) -> ()
  call @framed() : () -> ()
  ret
}

define internal @twice() {
^start:
  ret
}

define @exported() {
^start:
  ret
}

define internal @taken() {
^start:
  ret
}

define internal @wide(%x: i32) {
^start:
  ret
}

define internal @by(%p: i16 {byval = !pair}) {
^start:
  ret
}

define internal @dynamic(%n: i16) {
^start:
  %p = alloc %n {align = 2} : (i16) -> i16
  ret
}

define internal @var(%n: i16, ...) {
^start:
  ret
}

define internal @framed() {
^start:
  jump ^body

^body:
  %p = alloc 2 {align = 2} : (i16) -> i16
  ret
}

define internal @self() {
^start:
  call @self() : () -> ()
  ret
}
)");

  const auto &functions = log.runs.back().functions;
  CHECK(counter_value(functions[0], InlineCounter::CallsInlined) == 2);
  // @a holds the body of @b, so the count for @a includes the inlined call of @c.
  CHECK(counter_value(functions[1], InlineCounter::CallsInlined) == 2);
  CHECK(counter_value(functions[2], InlineCounter::CallsInlined) == 0);
}
