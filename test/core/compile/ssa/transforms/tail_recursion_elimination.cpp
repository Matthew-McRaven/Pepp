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

#include "core/compile/ir_ssa/transforms/tail_recursion_elimination.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::TailRecursionElimination);
}

// A module defining @f, and the count of recursive calls eliminated from it.
struct Row {
  std::string_view text;
  u64 eliminated = 0;
};
} // namespace

TEST_CASE("IL tail recursion elimination selects tail calls", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      {.text = "define @f(%n: i16) { ^start: %m = sub %n, 1 : (i16, i16) -> i16 call @f(%m) : (i16) -> () ret }",
       .eliminated = 1},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 nop : () -> () ret %r }",
       .eliminated = 1},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "store %n, @g : (i16, i16) -> () ret %r }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 ret %n }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 brif %r, ^one, ^two "
               "^one: ret 1 ^two: ret 2 }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (s16) -> i16 ret %r }"},
      // returns_value() never ends on ^loop without its bound.
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 jump ^loop ^loop: jump ^loop }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 jump ^join(%n, %r) "
               "^join(%x: i16, %y: i16): ret %x }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 jump ^done "
               "^done: store %n, @g : (i16, i16) -> () ret %r }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @g(%n) : (i16) -> i16 ret %r }"},
      // @g may keep the address of %s, so @f cannot reuse its frame.
      {.text = "define @f(%n: i16) -> i16 { ^start: %s = alloc 2 {align = 2} : (i16) -> i16 "
               "call @g(%s) : (i16) -> () %r = call @f(%n) : (i16) -> i16 ret %r }"},
      {.text = "!pair = {i16, i16} define @f(%p: i16 {byval = !pair}) -> i16 { ^start: "
               "%r = call @f(%p) : (i16 {byval = !pair}) -> i16 ret %r }"},
      {.text = "!pair = {i16, i16} define @f(%n: i16) -> !pair { ^start: %r = call @f(%n) : (i16) -> !pair ret %r }"},
      // The linker may pick another common definition of @f.
      {.text = "define common @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 ret %r }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %s = alloc %n {align = 2} : (i16) -> i16 "
               "%r = call @f(%n) : (i16) -> i16 ret %r }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "%s = mul %n, %r : (i16, i16) -> i16 ret %s }",
       .eliminated = 1},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "%s = add %r, %r : (i16, i16) -> i16 ret %s }"},
      // `sub` is not commutative, and OpcodeInfo lists no identity for `and`.
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "%s = sub %r, %n : (i16, i16) -> i16 ret %s }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "%s = and %r, %n : (i16, i16) -> i16 ret %s }"},
      {.text = "define @f(%x: f32) -> f32 { ^start: %r = call @f(%x) : (f32) -> f32 "
               "%s = add %r, %x : (f32, f32) -> f32 ret %s }"},
      {.text = "define @f(%n: i16) -> i16 { ^start: %r = call @f(%n) : (i16) -> i16 "
               "%s = add %r, %n : (i16, i16) -> i16 %t = add %s, %n : (i16, i16) -> i16 ret %t }"},
  };
  for (const auto &[text, eliminated] : rows) {
    INFO(text);
    CHECK(counter_value(rewrite(text), TailRecursionEliminationCounter::TailCallsEliminated) == eliminated);
  }
}

TEST_CASE("IL tail recursion elimination adds a loop header", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // An alloc is static only in the entry block, so %s stays there.
  const auto record = rewrite(R"(define @f(%n: i16, %m: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16  store %n, %s : (i16, i16) -> ()
  switch %n, ^base, [1: ^one, 2: ^two]
^base: jump ^join(7)
^one: %r = call @f(%m, 1) : (i16, i16) -> i16  jump ^inner(%r)
^two: %q = call @f(%m, %n) : (i16, i16) -> i16  ret %q
^inner(%x: i16): jump ^join(%x)
^join(%y: i16): ret %y
}
)");
  CHECK(*record.text == R"(define @f(%n: i16, %m: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16
  jump ^start.1(%n, %m)

^start.1(%n.1: i16, %m.1: i16):
  store %n.1, %s : (i16, i16) -> ()
  switch %n.1, ^base, [1: ^one, 2: ^two]

^base:
  jump ^join(7)

^one:
  nop : () -> ()
  jump ^start.1(%m.1, 1)

^two:
  nop : () -> ()
  jump ^start.1(%m.1, %n.1)

^join(%y: i16):
  ret %y
}
)");
  CHECK(counter_value(record, TailRecursionEliminationCounter::TailCallsEliminated) == 2);
}

TEST_CASE("IL tail recursion elimination accumulates through one operation",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // The add comes first in block order, so ^mul keeps its call.
  const auto record = rewrite(R"(define @f(%n: i16, %m: i16) -> i16 {
^start:
  switch %n, ^base, [1: ^one, 2: ^tail, 3: ^add, 4: ^mul]
^base: ret 5
^one: jump ^join(%m)
^tail: %t = call @f(%m, 1) : (i16, i16) -> i16  ret %t
^add: %r = call @f(%m, 2) : (i16, i16) -> i16  %s = add %n, %r : (i16, i16) -> i16  jump ^join(%s)
^mul: %q = call @f(%m, 3) : (i16, i16) -> i16  %p = mul %q, %n : (i16, i16) -> i16  jump ^join(%p)
^join(%y: i16): ret %y
}
)");
  CHECK(*record.text == R"(define @f(%n: i16, %m: i16) -> i16 {
^start:
  jump ^start.1(%n, %m, 0)

^start.1(%n.1: i16, %m.1: i16, %0: i16):
  switch %n.1, ^base, [1: ^one, 2: ^tail, 3: ^add, 4: ^mul]

^base:
  %1 = add %0, 5 : (i16, i16) -> i16
  ret %1

^one:
  jump ^join(%m.1)

^tail:
  nop : () -> ()
  jump ^start.1(%m.1, 1, %0)

^add:
  nop : () -> ()
  %s = add %n.1, %0 : (i16, i16) -> i16
  jump ^start.1(%m.1, 2, %s)

^mul:
  %q = call @f(%m.1, 3) : (i16, i16) -> i16
  %p = mul %q, %n.1 : (i16, i16) -> i16
  jump ^join(%p)

^join(%y: i16):
  %2 = add %0, %y : (i16, i16) -> i16
  ret %2
}
)");
  CHECK(counter_value(record, TailRecursionEliminationCounter::TailCallsEliminated) == 2);
  CHECK(counter_value(record, TailRecursionEliminationCounter::AccumulatorsAdded) == 1);
}
