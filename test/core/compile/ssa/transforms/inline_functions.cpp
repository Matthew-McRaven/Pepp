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
#include <string>
#include <string_view>
#include "../run_pass.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL inlining of a function called once", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diag;
  parse(diag, module, sources, R"(!pair = {i16, i16}
!triple = {i16, i16, i16}
!huge = {[16777216 x i8]}
declare @sink(i16)
@total = global <{i16 0}>
@zero = global <{i16 0, i16 0}>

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

define @aggregates(%p: i16) {
^start:
  call @by(%p) {loc = ["f.c", 3, 7]} : (i16 {byval = !pair}) -> ()
  %r = call @pick(%p) {loc = ["f.c", 4, 1]} : (i16) -> !pair
  call @sink(%r) : (i16) -> ()
  call @drop() : () -> !pair
  ret
}

define internal @by(%q: i16 {byval = !pair}) {
^start:
  store 1, %q : (i16, i16) -> ()
  ret
}

define internal @pick(%c: i16) -> !pair {
^start:
  %own = alloc 4 {align = 2} : (i16) -> i16
  store %c, %own : (i16, i16) -> ()
  brif %c, ^left, ^right

^left:
  ret %own

^right:
  ret @zero
}

define internal @drop() -> !pair { ^start: ret @zero }

define @keep(%n: i16) {
^start:
  call @twice() : () -> ()
  call @twice() : () -> ()
  call @exported() : () -> ()
  call @taken() : () -> ()
  store @taken, @total : (i16, i16) -> ()
  call @wide(%n) : (i16) -> ()
  call @dynamic(%n) : (i16) -> ()
  call @var(%n) : (i16) -> ()
  call @framed() : () -> ()
  call @other(%n) : (i16 {byval = !triple}) -> ()
  call @big(%n) : (i16 {byval = !huge}) -> ()
  ret
}

define internal @twice() { ^start: ret }
define @exported() { ^start: ret }
define internal @taken() { ^start: ret }
define internal @wide(%x: i32) { ^start: ret }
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
define internal @other(%q: i16 {byval = !pair}) { ^start: ret }
define internal @big(%q: i16 {byval = !huge}) { ^start: ret }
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
!triple = { i16, i16, i16 }
!huge = { [16777216 x i8] }

declare @sink(i16)

@total = global <{ i16 0 }>
@zero = global <{ i16 0, i16 0 }>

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

define @aggregates(%p: i16) {
^start:
  %q = alloc 4 {align = 2} : (i16) -> i16
  %r = alloc 4 {align = 2} : (i16) -> i16
  %own = alloc 4 {align = 2} : (i16) -> i16
  blit %p, %q {size = 4, loc = ["f.c", 3, 7]} : (i16, i16) -> ()
  %q.1 = copy %q {loc = ["f.c", 3, 7]} : (i16) -> i16
  store 1, %q.1 : (i16, i16) -> ()
  jump ^start.1

^start.1:
  %c = copy %p {loc = ["f.c", 4, 1]} : (i16) -> i16
  store %c, %own : (i16, i16) -> ()
  brif %c, ^left, ^right

^left:
  blit %own, %r {size = 4, loc = ["f.c", 4, 1]} : (i16, i16) -> ()
  jump ^start.2

^right:
  blit @zero, %r {size = 4, loc = ["f.c", 4, 1]} : (i16, i16) -> ()
  jump ^start.2

^start.2:
  %r.1 = copy %r {loc = ["f.c", 4, 1]} : (i16) -> i16
  call @sink(%r.1) : (i16) -> ()
  jump ^start.3

^start.3:
  ret
}

define @keep(%n: i16) {
^start:
  jump ^start.1

^start.1:
  jump ^start.2

^start.2:
  jump ^start.3

^start.3:
  jump ^start.4

^start.4:
  store @taken, @total : (i16, i16) -> ()
  call @wide(%n) : (i16) -> ()
  call @dynamic(%n) : (i16) -> ()
  call @var(%n) : (i16) -> ()
  call @framed() : () -> ()
  call @other(%n) : (i16 {byval = !triple}) -> ()
  call @big(%n) : (i16 {byval = !huge}) -> ()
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

define internal @other(%q: i16 {byval = !pair}) {
^start:
  ret
}

define internal @big(%q: i16 {byval = !huge}) {
^start:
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
  CHECK(counter_value(functions[2], InlineCounter::CallsInlined) == 3);
  CHECK(counter_value(functions[3], InlineCounter::CallsInlined) == 4);
}

TEST_CASE("IL inlining of a function with several calls", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  // @slots costs the threshold of 15, and @costly costs 16.
  const auto stores = [](std::string_view value, int count) {
    std::string ret;
    for (int i = 0; i < count; ++i) ret += "  store " + std::string(value) + ", @total : (i16, i16) -> ()\n";
    return ret;
  };
  const std::string slots = R"(define @slots(%x: i16) {
^start:
  %p = alloc 2 {align = 2} : (i16) -> i16
  %y = copy %x : (i16) -> i16
  store %y, %p : (i16, i16) -> ()
  %v = load %p : (i16) -> i16
)" + stores("%v", 15) + "  ret\n}\n";
  const std::string costly = "define @costly(%x: i16) {\n^start:\n" + stores("%x", 16) + "  ret\n}\n";

  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diag;
  const std::string text = R"(@total = global <{i16 0}>

define @main(%x: i16) -> i16 {
^start:
  %a = call @twice(%x) : (i16) -> i16
  %b = call @twice(%a) : (i16) -> i16
  %c = call @exported(%b) : (i16) -> i16
  %d = call @taken(%c) : (i16) -> i16
  %e = call @mixed(%d) : (i16) -> i16
  store @taken, @total : (i16, i16) -> ()
  call @slots(%e) : (i16) -> ()
  call @costly(%e) : (i16) -> ()
  call @merged() : () -> ()
  ret %e
}

define internal @twice(%x: i16) -> i16 {
^start:
  %r = call @mixed(%x) : (u16) -> i16
  ret %r
}

define internal @mixed(%x: i16) -> i16 {
^start:
  %r = add %x, 1 : (i16, i16) -> i16
  ret %r
}

define @exported(%x: i16) -> i16 { ^start: ret %x }
define internal @taken(%x: i16) -> i16 { ^start: ret %x }
)" + slots + costly + "define common @merged() { ^start: ret }\n";
  parse(diag, module, sources, text);
  REQUIRE(diag.count() == 0);

  const auto log = run_module_pass(module, sources, Pass::Inline, {Pass::BuildSSA});
  const std::string expected = R"(target pep10

@total = global <{ i16 0 }>

define @main(%x: i16) -> i16 {
^start:
  %p = alloc 2 {align = 2} : (i16) -> i16
  %x.1 = copy %x : (i16) -> i16
  %r = call @mixed(%x.1) : (u16) -> i16
  jump ^start.1(%r)

^start.1(%a: i16):
  %x.2 = copy %a : (i16) -> i16
  %r.1 = call @mixed(%x.2) : (u16) -> i16
  jump ^start.2(%r.1)

^start.2(%b: i16):
  %x.3 = copy %b : (i16) -> i16
  jump ^start.3(%x.3)

^start.3(%c: i16):
  %x.4 = copy %c : (i16) -> i16
  jump ^start.4(%x.4)

^start.4(%d: i16):
  %x.5 = copy %d : (i16) -> i16
  %r.2 = add %x.5, 1 : (i16, i16) -> i16
  jump ^start.5(%r.2)

^start.5(%e: i16):
  store @taken, @total : (i16, i16) -> ()
  %x.6 = copy %e : (i16) -> i16
  %y = copy %x.6 : (i16) -> i16
  store %y, %p : (i16, i16) -> ()
  %v = load %p : (i16) -> i16
)" + stores("%v", 15) + R"(  jump ^start.6

^start.6:
  call @costly(%e) : (i16) -> ()
  call @merged() : () -> ()
  ret %e
}

define internal @mixed(%x: i16) -> i16 {
^start:
  %r = add %x, 1 : (i16, i16) -> i16
  ret %r
}

define @exported(%x: i16) -> i16 {
^start:
  ret %x
}

define internal @taken(%x: i16) -> i16 {
^start:
  ret %x
}

)" + slots + "\n" + costly + "\ndefine common @merged() {\n^start:\n  ret\n}\n";
  CHECK(to_string(module, sources) == expected);

  const auto &functions = log.runs.back().functions;
  CHECK(counter_value(functions[0], InlineCounter::CallsInlined) == 6);
  CHECK(counter_value(functions[1], InlineCounter::CallsInlined) == 0);
}
