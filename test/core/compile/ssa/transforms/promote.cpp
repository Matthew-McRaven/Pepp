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
#include "core/compile/ir_ssa/transforms/promote.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>
#include "../run_pass.hpp"

TEST_CASE("IL slot promotion", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  const auto rewrite = [](std::string_view text) { return run_pass(text, pepp::tc::Pass::Promote, IlForm::General); };

  // The call takes the address in %p, a store writes the address in %q to memory, and the load and store of %m differ
  // in size.
  const auto record = rewrite(R"(define @f(%v: f32) -> i32 {
^start:
  %x = alloc 4 {align = 4} : (i16) -> i16
  %h = alloc 2 {align = 2} : (i16) -> i16
  %f = alloc 4 {align = 4} : (i16) -> i16
  %p = alloc 2 {align = 2} : (i16) -> i16
  %q = alloc 2 {align = 2} : (i16) -> i16
  %m = alloc 4 {align = 4} : (i16) -> i16
  store 1, %x : (i32, i16) -> ()
  store 2, %h : (i16, i16) -> ()
  store %v, %f : (f32, i16) -> ()
  store 3, %p : (i16, i16) -> ()
  store 4, %m : (i32, i16) -> ()
  call @g(%p) : (i16) -> ()
  store %q, @word : (i16, i16) -> ()
  %a = load %x : (i16) -> i32
  %b = load.s16 %h : (i16) -> i32
  %c = load %f : (i16) -> i32
  %d = load.s16 %m : (i16) -> i32
  ret %a
}
)");
  CHECK(counter_value(record, PromoteCounter::SlotsPromoted) == 3);
  const auto remark_names = record.remarks | std::views::transform(&pepp::tc::observe::Remark::name);
  CHECK(std::ranges::equal(remark_names, std::vector<std::string>{"SlotEscapes", "SlotEscapes", "SlotMixedSizes"}));
  CHECK(*record.text == R"(define @f(%v: f32) -> i32 {
^start:
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  %p = alloc 2 {align = 2} : (i16) -> i16
  %q = alloc 2 {align = 2} : (i16) -> i16
  %m = alloc 4 {align = 4} : (i16) -> i16
  %x = copy 1 : (i32) -> i32
  %h = copy 2 : (i16) -> i16
  %f = copy %v : (f32) -> f32
  store 3, %p : (i16, i16) -> ()
  store 4, %m : (i32, i16) -> ()
  call @g(%p) : (i16) -> ()
  store %q, @word : (i16, i16) -> ()
  %a = copy %x : (i32) -> i32
  %b = ext.s16 %h : (i16) -> i32
  %c = bitcast %f : (f32) -> i32
  %d = load.s16 %m : (i16) -> i32
  ret %a
}
)");

  // With no store to give %s a class, each copy takes the class of its load.
  const auto never_stored = rewrite(R"(define @g() -> i32 {
^start:
  %s = alloc 4 {align = 4} : (i16) -> i16
  %a = load %s : (i16) -> i32
  %b = load %s : (i16) -> f32
  ret %a
}
)");
  CHECK(counter_value(never_stored, PromoteCounter::SlotsPromoted) == 1);
  REQUIRE(never_stored.remarks.size() == 1);
  CHECK(never_stored.remarks[0].name == "SlotNeverStored");
  CHECK(*never_stored.text == R"(define @g() -> i32 {
^start:
  nop : () -> ()
  %a = copy undef : (i32) -> i32
  %b = copy undef : (f32) -> f32
  ret %a
}
)");

  // A volatile store leaves its slot, and the load from it, in memory.
  const std::string_view volatile_slot = R"(define @h() -> i16 {
^start:
  %v = alloc 2 {align = 2} : (i16) -> i16
  store 1, %v {volatile} : (i16, i16) -> ()
  %a = load %v : (i16) -> i16
  ret %a
}
)";
  CHECK(*rewrite(volatile_slot).text == volatile_slot);

  // The path from ^start to ^end loads %s before any store, so promote() replaces the alloc with a copy of undef.
  // build_ssa() then joins both definitions of %s with a parameter of ^end.
  const auto undef_slot = rewrite(R"(define @k(%c: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16
  brif %c, ^then, ^end

^then:
  store 1, %s : (i16, i16) -> ()
  jump ^end

^end:
  %a = load %s : (i16) -> i16
  ret %a
}
)");
  CHECK(counter_value(undef_slot, PromoteCounter::BlockParamsInserted) == 1);
  REQUIRE(undef_slot.remarks.size() == 1);
  CHECK(undef_slot.remarks[0].message == "%s may be read before it is stored to");
  CHECK(*undef_slot.text == R"(define @k(%c: i16) -> i16 {
^start:
  %s = copy undef : (i16) -> i16
  brif %c, ^then, ^end(%s)

^then:
  %s.1 = copy 1 : (i16) -> i16
  jump ^end(%s.1)

^end(%s.2: i16):
  %a = copy %s.2 : (i16) -> i16
  ret %a
}
)");
}
