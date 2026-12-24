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

#include "core/compile/ir_ssa/transforms/redundant_loads.hpp"
#include <catch/catch.hpp>
#include <span>
#include <string>
#include <string_view>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::EliminateRedundantLoads);
}

// Returns the printed definition of a temporary, up to its trailing type (e.g., copy %v).
std::string definition(std::string_view text, std::string_view name) {
  const std::string prefix = "\n  " + std::string(name) + " = ";
  const auto start = text.find(prefix);
  REQUIRE(start != std::string_view::npos);
  const auto rest = text.substr(start + prefix.size());
  return std::string(rest.substr(0, rest.find(" : ")));
}

// Runs the pass over a function holding the instructions, and returns the definition of %r.
std::string definition_after_pass(std::string_view body) {
  // @a, @b and @c are internal, so a store to one cannot clobber a load of another.
  const std::string text = "@a = internal global <{i32 0}> @b = internal global <{i32 0}> "
                           "@c = internal global <{i32 0}> define @f(%v: i16, %q: i16, %f: f32, %n: i32) { ^start: " +
                           std::string(body) + " ret }";
  return definition(*rewrite(text).text, "%r");
}

struct Row {
  std::string_view body, expected;
};

// Checks the definition of %r in each row.
void check_rows(std::span<const Row> rows) {
  for (const auto &[body, expected] : rows) {
    INFO(body);
    CHECK(definition_after_pass(body) == expected);
  }
}
} // namespace

TEST_CASE("IL redundant load elimination in one block", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      {"store %v, @g : (i16, i16) -> () %a = load @g : (i16) -> i16 %r = load @g : (i16) -> i16", "copy %v"},
      {"store %v, @g : (i16, i16) -> () %a = load @g {volatile} : (i16) -> i16 %r = load @g : (i16) -> i16", "copy %v"},
      {"store %v, @g : (i16, i16) -> () %r = load @g {volatile} : (i16) -> i16", "load @g {volatile}"},
      {"store.i8 %v, @g : (i16, i16) -> () %r = load.s8 @g : (i16) -> i16", "ext.s8 %v"},
      {"store.i8 %v, @g : (i16, i16) -> () %r = load.u8 @g : (i16) -> i16", "ext.u8 %v"},
      {"store.i8 %v, @g : (i16, i16) -> () %r = load.s8 @g : (i16) -> i32", "ext.s8 %v"},
      {"store.i8 -1, @g : (i16, i16) -> () %r = load.u8 @g : (i16) -> i16", "ext.u8 -1"},
      {"%a = load.s8 @g : (i16) -> i16 %r = load.s8 @g : (i16) -> i16", "copy %a"},
      {"%a = load.s8 @g : (i16) -> i16 %r = load.s8 @g : (i16) -> i32", "ext.s8 %a"},
      // The pass inserts no trunc, so the i32 in %a cannot replace the load.
      {"%a = load.s8 @g : (i16) -> i32 %r = load.s8 @g : (i16) -> i16", "load.s8 @g"},
      {"store %f, @g : (f32, i16) -> () %r = load @g : (i16) -> f32", "copy %f"},
      {"store %f, @g : (f32, i16) -> () %r = load @g : (i16) -> i32", "bitcast %f"},
      // The stored float would need a bitcast before the ext.
      {"store %f, @g : (f32, i16) -> () %r = load.s32 @g : (i16) -> i64", "load.s32 @g"},
      {"store 7, @g : (i32, i16) -> () %r = load @g : (i16) -> f32", "bitcast 7"},
      {"store %v, @g : (i16, i16) -> () call @h() : () -> () %r = load @g : (i16) -> i16", "load @g"},
      {"store %v, @g : (i16, i16) -> () vastart %q : (i16) -> () %r = load @g : (i16) -> i16", "load @g"},
      {"store %v, @g : (i16, i16) -> () store %v, %q : (i16, i16) -> () %r = load @g : (i16) -> i16", "load @g"},
      {"store %v, @g : (i16, i16) -> () store 1, undef : (i16, i16) -> () %r = load @g : (i16) -> i16", "load @g"},
      {"store %v, @g {volatile} : (i16, i16) -> () %r = load @g : (i16) -> i16", "load @g"},
      {"store %v, @g : (i16, i16) -> () %r = load.u8 @g : (i16) -> i16", "load.u8 @g"},
      {"store %v, @g : (i16, i16) -> () %r = load @g+1 : (i16) -> i16", "load @g+1"},
      {"store %v, @g : (i16, i16) -> () %r = load undef : (i16) -> i16", "load undef"},
      {"%s = alloc 2 {align = 2} : (i16) -> i16 store %v, %s : (i16, i16) -> () call @h() : () -> () "
       "%r = load %s : (i16) -> i16",
       "copy %v"},
      // Neither store can write @a, which is internal and whose address never escapes.
      {"store %v, @a : (i16, i16) -> () store 1, @g : (i16, i16) -> () store 2, %q : (i16, i16) -> () "
       "%r = load @a : (i16) -> i16",
       "copy %v"},
      {"store %v, @a : (i16, i16) -> () call @h() : () -> () %r = load @a : (i16) -> i16", "load @a"},
      {"store %v, @a+2 : (i16, i16) -> () blit @a, @b {size = 4} : (i16, i16) -> () "
       "store 1, @a+2 : (i16, i16) -> () %r = load @b+2 : (i16) -> i16",
       "copy %v"},
      {"store %v, @a+2 : (i16, i16) -> () blit @a, @b {size = 3} : (i16, i16) -> () "
       "store 1, @a+2 : (i16, i16) -> () %r = load @b+2 : (i16) -> i16",
       "load @b+2"},
  };
  check_rows(rows);
}

TEST_CASE("IL redundant load elimination across blocks", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      // The search passes the replaced %a and reaches %first on both paths, so ^join needs no parameter.
      {"%first = load @g : (i16) -> i16 brif %q, ^then, ^join ^then: %a = load @g : (i16) -> i16 jump ^join "
       "^join: %r = load @g : (i16) -> i16",
       "copy %first"},
      {"brif %q, ^then, ^join ^then: store %v, @g : (i16, i16) -> () jump ^join ^join: %r = load @g : (i16) -> i16",
       "load @g"},
      {"brif %q, ^then, ^else ^then: store %f, @g : (f32, i16) -> () jump ^join "
       "^else: store %n, @g : (i32, i16) -> () jump ^join ^join: %r = load @g : (i16) -> i32",
       "load @g"},
      {"store %v, @g : (i16, i16) -> () jump ^join ^dead: store %v, @g : (i16, i16) -> () jump ^join "
       "^join: %r = load @g : (i16) -> i16",
       "load @g"},
      // The search first skips %a, leaving %v as the only value.
      {"store %v, @g : (i16, i16) -> () jump ^loop ^loop: %r = load @g : (i16) -> i16 "
       "%a = load @g : (i16) -> i16 brif %q, ^loop, ^exit ^exit:",
       "copy %v"},
      {"jump ^loop ^loop: %p = load @g {volatile} : (i16) -> i16 %r = load %p : (i16) -> i16 "
       "brif %q, ^loop, ^exit ^exit:",
       "load %p"},
      {"jump ^loop ^loop: %r = load @g+2 : (i16) -> i16 store.i8 %q, @g+3 : (i16, i16) -> () "
       "brif %q, ^loop, ^exit ^exit:",
       "load @g+2"},
      // The search for @b+2 starts above the second blit, so the store of 1 cannot clobber it.
      {"store %v, @a+2 : (i16, i16) -> () blit @a, @b {size = 4} : (i16, i16) -> () jump ^next "
       "^next: blit @b, @c {size = 4} : (i16, i16) -> () store 1, @b+2 : (i16, i16) -> () "
       "%r = load @c+2 : (i16) -> i16",
       "copy %v"},
      // Past a blit, the search stops at a join, even one needing no parameter.
      {"store %v, @a : (i16, i16) -> () brif %q, ^then, ^join ^then: jump ^join "
       "^join: blit @a, @b {size = 2} : (i16, i16) -> () %r = load @b : (i16) -> i16",
       "load @b"},
  };
  check_rows(rows);
}

TEST_CASE("IL redundant load elimination adds parameters at joins",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto record = rewrite(R"(define @merge(%c: i16, %v: i16, %w: i16) {
^start:
  store %v, @g : (i16, i16) -> ()
  brif %c, ^a, ^b
^a:
  store %w, @g : (i16, i16) -> ()
  %a.byte = load.s8 @g+2 : (i16) -> i16
  brif %c, ^join(1), ^join(2)
^b:
  %b.byte = load.s8 @g+2 : (i16) -> i16
  jump ^join(3)
^join(%k: i16):
  brif %c, ^k, ^l
^k:
  %x = load @g : (i16) -> i16
  %x.byte = load.s8 @g+2 : (i16) -> i16
  ret
^l:
  %y = load @g : (i16) -> i16
  ret
}
)");
  CHECK(*record.text == R"(define @merge(%c: i16, %v: i16, %w: i16) {
^start:
  store %v, @g : (i16, i16) -> ()
  brif %c, ^a, ^b

^a:
  store %w, @g : (i16, i16) -> ()
  %a.byte = load.s8 @g+2 : (i16) -> i16
  brif %c, ^join(1, %w, %a.byte), ^join(2, %w, %a.byte)

^b:
  %b.byte = load.s8 @g+2 : (i16) -> i16
  jump ^join(3, %v, %b.byte)

^join(%k: i16, %0: i16, %1: i16):
  brif %c, ^k, ^l

^k:
  %x = copy %0 : (i16) -> i16
  %x.byte = copy %1 : (i16) -> i16
  ret

^l:
  %y = copy %0 : (i16) -> i16
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 2);
}

TEST_CASE("IL redundant load elimination moves loads out of loops",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto bound = rewrite(R"(define @bound(%q: i16) {
^start: jump ^loop(0)
^loop(%i: i16):
  %n = load @g : (i16) -> i16
  %field = add %q, 2 : (i16, i16) -> i16
  %m = load %field : (i16) -> i16
  %again = load @g : (i16) -> i16
  %next = add %i, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit
^exit: ret })");
  CHECK(bound.text->contains("  %0 = load @g : (i16) -> i16\n  %1 = add %q, 2 : (i16, i16) -> i16\n"
                             "  %2 = load %1 : (i16) -> i16\n  jump ^loop(0)\n"));
  CHECK(definition(*bound.text, "%n") == "copy %0");
  CHECK(definition(*bound.text, "%m") == "copy %2");
  CHECK(definition(*bound.text, "%again") == "copy %0");
  CHECK(counter_value(bound, RedundantLoadsCounter::LoadsReplaced) == 3);
  CHECK(counter_value(bound, RedundantLoadsCounter::LoadsInserted) == 2);
  CHECK(counter_value(bound, RedundantLoadsCounter::BlockParamsInserted) == 0);

  // An untyped i16 load would read two bytes, so the inserted load is a load.s8.
  const auto stored = rewrite(R"(define @stored(%n: i16) {
^start: jump ^loop
^loop:
  %x = load.s8 @g : (i16) -> i16
  %next = add %x, 1 : (i16, i16) -> i16
  store.i8 %next, @g : (i16, i16) -> ()
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop, ^exit
^exit: ret })");
  CHECK(stored.text->contains("  %0 = load.s8 @g : (i16) -> i16\n  jump ^loop(%0)\n"));
  CHECK(stored.text->contains("  brif %more, ^loop(%next), ^exit\n"));
  CHECK(definition(*stored.text, "%x") == "ext.s8 %1");
  CHECK(counter_value(stored, RedundantLoadsCounter::LoadsReplaced) == 1);
  CHECK(counter_value(stored, RedundantLoadsCounter::LoadsInserted) == 1);
  CHECK(counter_value(stored, RedundantLoadsCounter::BlockParamsInserted) == 1);

  // The pass moves %x out of one loop at a time.
  const auto nested = rewrite(R"(define @nested(%n: i16) {
^start: jump ^outer(0)
^outer(%i: i16): jump ^inner(0)
^inner(%j: i16):
  %x = load.s8 @g : (i16) -> i32
  %jn = add %j, 1 : (i16, i16) -> i16
  %less = cmp.slt %jn, %n : (i16, i16) -> i16
  brif %less, ^inner(%jn), ^latch
^latch:
  %in = add %i, 1 : (i16, i16) -> i16
  %again = cmp.slt %in, %n : (i16, i16) -> i16
  brif %again, ^outer(%in), ^exit
^exit: ret })");
  CHECK(nested.text->contains("  %0 = load.s8 @g : (i16) -> i32\n  jump ^outer(0)\n"));
  CHECK(definition(*nested.text, "%1") == "copy %0");
  CHECK(definition(*nested.text, "%x") == "copy %1");
  CHECK(counter_value(nested, RedundantLoadsCounter::LoadsReplaced) == 2);
  CHECK(counter_value(nested, RedundantLoadsCounter::LoadsInserted) == 2);
  CHECK(counter_value(nested, RedundantLoadsCounter::BlockParamsInserted) == 0);
}
