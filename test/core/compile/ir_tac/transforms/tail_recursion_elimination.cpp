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

#include "core/compile/ir_tac/transforms/tail_recursion_elimination.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::tac;

pepp::tc::remarks::FunctionRecord rewrite(std::string_view text) {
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
  const auto record = run_case_function("tail_recursion_elimination", "f");
  CHECK(counter_value(record, TailRecursionEliminationCounter::TailCallsEliminated) == 2);
}

TEST_CASE("IL tail recursion elimination accumulates through one operation",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto record = run_case_function("tail_recursion_elimination", "g");
  CHECK(counter_value(record, TailRecursionEliminationCounter::TailCallsEliminated) == 2);
  CHECK(counter_value(record, TailRecursionEliminationCounter::AccumulatorsAdded) == 1);
}
