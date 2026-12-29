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

#include "core/compile/ir_tac/interpret/interpreter.hpp"
#include <catch/catch.hpp>
#include "core/compile/ir_tac/transforms/destruct_ssa.hpp"
#include "parse_function.hpp"

TEST_CASE("IL interpreter", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  // @fact calls itself through a pointer stored in @table, and multiplies with @__mulhi3, which has no definition.
  // @wide divides 0x60003 by 3 with @__udivsi3, and returns the high word times 16 plus the low word. It first copies
  // the quotient onto itself, since equal regions are legal. @overlap copies 4 bytes to an address 2 bytes past the
  // source, and the copy fails.
  // @records passes the pair (3, 4) to @swap, which zeroes the first member of its copy and returns (4, 3) in its
  // alloc. @records returns 100 times its first member, plus 10 times the result's first member, plus the result's
  // second. @unpaired passes the pair to @swap without byval.
  // Each of @argument, @unsigned_result and @unsigned_caller fails on a value without its extension. @argument passes
  // 255 to an s8 parameter through an i16 signature, @unsigned_result returns -1 as u8, and @unsigned_caller reads
  // @extended's result of -128 through a u8 signature.
  parse_module(R"(target pep10
!pair = { i16, i16 }
@table = constant <{ i16 @fact }>
declare @__mulhi3(i16, i16) -> i16
declare @__udivsi3(i32, i32) -> i32
declare @__umodhi3(i16, i16, i16) -> i16

define @fact(%n: i16) -> i16 {
^start:
  nop : () -> ()
  %small = cmp.sle %n, 1 : (i16, i16) -> i16
  brif %small, ^one, ^recurse

^one:
  ret 1

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %f = load @table : (i16) -> i16
  %r = call %f(%m) : (i16) -> i16
  %p = call @__mulhi3(%n, %r) : (i16, i16) -> i16
  ret %p
}

define @main() -> i16 {
^start:
  %r = call @fact(5) : (i16) -> i16
  ret %r
}

define @wide() -> i16 {
^start:
  %slot = alloc 4 {align = 2} : (i16) -> i16
  %quotient = call @__udivsi3(393219, 3) : (i32, i32) -> i32
  store %quotient, %slot : (i32, i16) -> ()
  blit %slot, %slot {size = 4} : (i16, i16) -> ()
  %high = load %slot : (i16) -> i16
  %low_address = add %slot, 2 : (i16, i16) -> i16
  %low = load %low_address : (i16) -> i16
  %scaled = shl %high, 4 : (i16, i16) -> i16
  %r = add %scaled, %low : (i16, i16) -> i16
  ret %r
}

define @overlap() {
^start:
  %from = alloc 6 {align = 2} : (i16) -> i16
  %to = add %from, 2 : (i16, i16) -> i16
  blit %from, %to {size = 4} : (i16, i16) -> ()
  ret
}

define @arity() -> i16 {
^start:
  %r = call @__umodhi3(1, 2, 3) : (i16, i16, i16) -> i16
  ret %r
}

define @swap(%p: i16 {byval = !pair}) -> !pair {
^start:
  %out = alloc 4 {align = 2} : (i16) -> i16
  %a = load %p : (i16) -> i16
  %b_address = add %p, 2 : (i16, i16) -> i16
  %b = load %b_address : (i16) -> i16
  store 0, %p : (i16, i16) -> ()
  store %b, %out : (i16, i16) -> ()
  %out_b = add %out, 2 : (i16, i16) -> i16
  store %a, %out_b : (i16, i16) -> ()
  ret %out
}

define @records() -> i16 {
^start:
  %in = alloc 4 {align = 2} : (i16) -> i16
  store 3, %in : (i16, i16) -> ()
  %in_b = add %in, 2 : (i16, i16) -> i16
  store 4, %in_b : (i16, i16) -> ()
  %r = call @swap(%in) : (i16 {byval = !pair}) -> !pair
  %kept = load %in : (i16) -> i16
  %first = load %r : (i16) -> i16
  %r_b = add %r, 2 : (i16, i16) -> i16
  %second = load %r_b : (i16) -> i16
  %hundreds = mul %kept, 100 : (i16, i16) -> i16
  %tens = mul %first, 10 : (i16, i16) -> i16
  %sum = add %hundreds, %tens : (i16, i16) -> i16
  %result = add %sum, %second : (i16, i16) -> i16
  ret %result
}

define @unpaired() -> i16 {
^start:
  %in = alloc 4 {align = 2} : (i16) -> i16
  %r = call @swap(%in) : (i16) -> !pair
  ret 0
}

define @signed_byte(%c: s8) -> i16 {
^start:
  ret %c
}

define @extended() -> i16 {
^start:
  %r = call @signed_byte(-128) : (s8) -> i16
  ret %r
}

define @argument() -> i16 {
^start:
  %r = call @signed_byte(255) : (i16) -> i16
  ret %r
}

define @unsigned_result() -> u8 {
^start:
  ret -1
}

define @unsigned_caller() -> i16 {
^start:
  %r = call @extended() : () -> u8
  ret %r
}

define @spin() {
^start:
  jump ^loop

^loop:
  jump ^loop
}

define @null() -> i16 {
^start:
  %v = load 0 : (i16) -> i16
  ret %v
}
)",
               module, sources);

  const auto factorial = run(module, "main");
  REQUIRE(factorial);
  CHECK(factorial->value == std::optional<i64>{120});
  // @main takes 2 steps. @fact takes 7 for each n from 5 down to 2 and 3 for n = 1. The total excludes the nop.
  CHECK(factorial->steps == 2 + 4 * 7 + 3);
  const auto wide = run(module, "wide");
  REQUIRE(wide);
  CHECK(wide->value == std::optional<i64>{0x21});
  const auto records = run(module, "records");
  REQUIRE(records);
  CHECK(records->value == std::optional<i64>{343});
  for (const auto *mismatched : {"arity", "unpaired"}) {
    const auto result = run(module, mismatched);
    REQUIRE_FALSE(result);
    CHECK(result.error().code == RunErrorCode::CallMismatch);
  }
  const auto extended = run(module, "extended");
  REQUIRE(extended);
  CHECK(extended->value == std::optional<i64>{-128});
  const auto argument = run(module, "argument");
  REQUIRE_FALSE(argument);
  CHECK(argument.error().code == RunErrorCode::UnextendedValue);
  CHECK(to_string(argument.error()) ==
        "@argument ^start: a narrow argument or result of @signed_byte is not sign- or zero-extended");
  for (const auto *unextended : {"unsigned_result", "unsigned_caller"}) {
    const auto result = run(module, unextended);
    REQUIRE_FALSE(result);
    CHECK(result.error().code == RunErrorCode::UnextendedValue);
  }
  const auto spin = run(module, "spin", RunLimits{.steps = 100});
  REQUIRE_FALSE(spin);
  CHECK(spin.error().code == RunErrorCode::StepLimit);
  // @main calls @fact(5), which nests 4 more calls.
  const auto nested = run(module, "main", RunLimits{.call_depth = 4});
  REQUIRE_FALSE(nested);
  CHECK(to_string(nested.error()) == "@fact ^start: calls nest deeper than the limit");
  const auto null = run(module, "null");
  REQUIRE_FALSE(null);
  CHECK(to_string(null.error()) == "@null ^start: an access outside the program's memory");
  const auto overlap = run(module, "overlap");
  REQUIRE_FALSE(overlap);
  CHECK(to_string(overlap.error()) == "@overlap ^start: a copy between partly overlapping regions");
  const auto parameters = run(module, "fact");
  REQUIRE_FALSE(parameters);
  CHECK(parameters.error().code == RunErrorCode::EntryHasParameters);
  const auto missing = run(module, "missing");
  REQUIRE_FALSE(missing);
  CHECK(to_string(missing.error()) == "no function @missing");
  // Run @fact again with its cmp inside the brif.
  for (const auto &fn : module.functions) destruct_ssa(*fn);
  CHECK(module.functions.front()->entry()->terminator.has_comparison());
  const auto out_of_ssa_result = run(module, "main");
  REQUIRE(out_of_ssa_result);
  CHECK(out_of_ssa_result->value == factorial->value);
}

TEST_CASE("IL interpreter passes unnamed arguments", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  // @unnamed returns 16 times the low word of its i32 argument, plus the second member of its pair argument.
  parse_module(R"(target pep10
!pair = { i16, i16 }

define @unnamed(%n: i16, ...) -> i16 {
^start:
  %list = alloc 2 {align = 2} : (i16) -> i16
  vastart %list : (i16) -> ()
  %first = load %list : (i16) -> i16
  %low_address = add %first, 2 : (i16, i16) -> i16
  %low = load %low_address : (i16) -> i16
  %second_address = add %first, 6 : (i16, i16) -> i16
  %second = load %second_address : (i16) -> i16
  %scaled = shl %low, 4 : (i16, i16) -> i16
  %r = add %scaled, %second : (i16, i16) -> i16
  ret %r
}

define @main() -> i16 {
^start:
  %in = alloc 4 {align = 2} : (i16) -> i16
  %in_second = add %in, 2 : (i16, i16) -> i16
  store 4, %in_second : (i16, i16) -> ()
  %r = call @unnamed(1, 3, %in) : (i16, i32, i16 {byval = !pair}, ...) -> i16
  ret %r
}
)",
               module, sources);
  const auto result = run(module, "main");
  REQUIRE(result);
  CHECK(result->value == std::optional<i64>{0x34});
}

TEST_CASE("IL interpreter passes argc and argv to main", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  // @main returns 100 * argc + 10 * (argv[0][0] == 0) + (argv[1] == 0).
  parse_module(R"(target rv32
define @main(%argc: i32, %argv: i32) -> i32 {
^start:
  %name = load %argv : (i32) -> i32
  %first = load.u8 %name : (i32) -> i32
  %empty = cmp.eq %first, 0 : (i32, i32) -> i32
  %argv1_address = add %argv, 4 : (i32, i32) -> i32
  %argv1 = load %argv1_address : (i32) -> i32
  %is_null = cmp.eq %argv1, 0 : (i32, i32) -> i32
  %hundreds = mul %argc, 100 : (i32, i32) -> i32
  %tens = mul %empty, 10 : (i32, i32) -> i32
  %sum = add %hundreds, %tens : (i32, i32) -> i32
  %r = add %sum, %is_null : (i32, i32) -> i32
  ret %r
}

define @other(%argc: i32, %argv: i32) -> i32 {
^start:
  ret %argc
}
)",
               module, sources);
  const auto result = run(module, "main");
  REQUIRE(result);
  CHECK(result->value == std::optional<i64>{111});
  const auto other = run(module, "other");
  REQUIRE_FALSE(other);
  CHECK(other.error().code == RunErrorCode::EntryHasParameters);
}

TEST_CASE("IL interpreter links modules", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;
  Module program, library;
  pepp::tc::support::SourceFileTable sources;
  // !unused shifts !pair's TypeID. The digits of @main's result show which definitions it used.
  parse_module(R"(target pep10
!unused = { i16 }
!pair = { i16, i16 }
@value = internal global <{ i16 3 }>
@shared = global <{ i16 4 }>
declare @get() -> i16
declare @sum(i16 {byval = !pair}) -> i16

define available_externally @replaced() -> i16 {
^start:
  ret 0
}

define @main() -> i16 {
^start:
  %a = call @replaced() : () -> i16
  %b = call @get() : () -> i16
  %c = load @value : (i16) -> i16
  %d = load @remote : (i16) -> i16
  %high = mul %a, 10000 : (i16, i16) -> i16
  %middle = mul %b, 100 : (i16, i16) -> i16
  %low = mul %c, 10 : (i16, i16) -> i16
  %sum = add %high, %middle : (i16, i16) -> i16
  %sum.1 = add %sum, %low : (i16, i16) -> i16
  %r = add %sum.1, %d : (i16, i16) -> i16
  ret %r
}

define @records() -> i16 {
^start:
  %in = alloc 4 {align = 2} : (i16) -> i16
  store 3, %in : (i16, i16) -> ()
  %in_b = add %in, 2 : (i16, i16) -> i16
  store 4, %in_b : (i16, i16) -> ()
  %r = call @sum(%in) : (i16 {byval = !pair}) -> i16
  ret %r
}
)",
               program, sources);
  parse_module(R"(target pep10
!pair = { i16, i16 }
@value = internal global <{ i16 5 }>
@shared = global <{ i16 6 }>
@remote = global <{ i16 7 }>

define @replaced() -> i16 {
^start:
  ret 2
}

define @get() -> i16 {
^start:
  %own = load @value : (i16) -> i16
  %first = load @shared : (i16) -> i16
  %tens = mul %own, 10 : (i16, i16) -> i16
  %r = add %tens, %first : (i16, i16) -> i16
  ret %r
}

define @sum(%p: i16 {byval = !pair}) -> i16 {
^start:
  %a = load %p : (i16) -> i16
  %b_address = add %p, 2 : (i16, i16) -> i16
  %b = load %b_address : (i16) -> i16
  %tens = mul %a, 10 : (i16, i16) -> i16
  %r = add %tens, %b : (i16, i16) -> i16
  ret %r
}
)",
               library, sources);

  const Module *const modules[] = {&program, &library};
  const auto linked = run(modules, "main");
  REQUIRE(linked);
  CHECK(linked->value == std::optional<i64>{25437});
  const auto records = run(modules, "records");
  REQUIRE(records);
  CHECK(records->value == std::optional<i64>{34});
}
