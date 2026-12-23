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

#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include <catch/catch.hpp>
#include "core/compile/ir_ssa/transforms/build_tac.hpp"
#include "core/langs/ssa/parser.hpp"

TEST_CASE("IL interpreter", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diagnostics;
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
  parse(diagnostics, module, sources, R"(target pep10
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
)");
  REQUIRE(diagnostics.count() == 0);

  const auto factorial = run(module, "main");
  REQUIRE(factorial);
  CHECK(factorial->value == std::optional<i64>{120});
  // @main executes a call and a ret. For each n from 5 down to 2, @fact executes 7 instructions and jumps. For n = 1,
  // it executes 3. The total excludes the nop.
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
  CHECK(to_string(argument.error(), module) ==
        "@argument ^start: a narrow argument or result of @signed_byte is not sign- or zero-extended");
  for (const auto *unextended : {"unsigned_result", "unsigned_caller"}) {
    const auto result = run(module, unextended);
    REQUIRE_FALSE(result);
    CHECK(result.error().code == RunErrorCode::UnextendedValue);
  }
  const auto spin = run(module, "spin", RunLimits{.steps = 100});
  REQUIRE_FALSE(spin);
  CHECK(spin.error().code == RunErrorCode::StepLimit);
  const auto null = run(module, "null");
  REQUIRE_FALSE(null);
  CHECK(to_string(null.error(), module) == "@null ^start: an access outside the program's memory");
  const auto overlap = run(module, "overlap");
  REQUIRE_FALSE(overlap);
  CHECK(to_string(overlap.error(), module) == "@overlap ^start: a copy between partly overlapping regions");
  const auto parameters = run(module, "fact");
  REQUIRE_FALSE(parameters);
  CHECK(parameters.error().code == RunErrorCode::EntryHasParameters);
  const auto missing = run(module, "missing");
  REQUIRE_FALSE(missing);
  CHECK(to_string(missing.error(), module) == "no function @missing");
  // Run @fact again with its cmp inside the brif.
  for (const auto &fn : module.functions) build_tac(*fn);
  CHECK(module.functions.front()->start()->jump.has_comparison());
  const auto tac_result = run(module, "main");
  REQUIRE(tac_result);
  CHECK(tac_result->value == factorial->value);
}
