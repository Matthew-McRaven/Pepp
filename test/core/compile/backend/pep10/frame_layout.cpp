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

#include "core/compile/backend/pep10/frame_layout.hpp"
#include <catch/catch.hpp>
#include <optional>
#include <stdexcept>
#include <vector>
#include "../../ssa/parse_function.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"

TEST_CASE("Pep/10 frame layout", "[scope:core][scope:core.compile][kind:unit][arch:pep10][!throws]") {
  using namespace pepp::tc;
  using ralloc::RegisterID;

  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(!trio = { i8, i8, i8 }
define @f(%a: i16, %b: i16, %s: i16 {byval = !trio}) -> i16 {
^start:
  %byte = alloc 1 {align = 1} : (i16) -> i16
  %word = alloc 2 {align = 2} : (i16) -> i16
  %p = add %word, 2 : (i16, i16) -> i16
  %wide = load @g : (i16) -> i32
  %reg = add %a, %b : (i16, i16) -> i16
  %unread = copy %wide : (i32) -> i32
  store %p, %byte : (i16, i16) -> ()
  jump ^later

^later:
  %rec = call @g() : () -> !trio
  %big = load @g : (i16) -> i32
  %unread = copy %big : (i32) -> i32
  %late = add %reg, 1 : (i16, i16) -> i16
  ret %late
}
)",
                                           module, sources);
  // The parser numbers temporaries from 1 as they first appear. The order here is %a, %b, %s, %byte, %word, %p, %wide,
  // %reg, %unread, %rec, %big and %late.
  ralloc::RegisterAssignment assignment{std::vector<RegisterID>(fn.tmps.size())};
  assignment.registers[2] = backend::pep10::register_x;
  assignment.registers[8] = backend::pep10::register_a;
  const backend::pep10::FrameLayout frame =
      backend::pep10::compute_frame_layout({.fn = fn, .module = module}, assignment);
  // The stack arguments %b and %s lie above the frame and the return address. The call result %rec has memory after the
  // allocs, although nothing reads it. %late shares %a's slot. %big is an i32, so it shares %wide's slot rather than
  // %a's.
  const std::vector<std::optional<u32>> expected{std::nullopt, 8, 16, 18, 0, 2, std::nullopt, 10, std::nullopt,
                                                 std::nullopt, 4, 10, 8};
  CHECK(frame.offsets == expected);
  CHECK(frame.size == 14);

  ssa::Module late_module;
  const ssa::Function &late_alloc = parse_function(R"(define @g() {
^start:
  jump ^later

^later:
  %x = alloc 2 {align = 2} : (i16) -> i16
  ret
}
)",
                                                   late_module, sources);
  const ralloc::RegisterAssignment in_memory{std::vector<RegisterID>(late_alloc.tmps.size())};
  CHECK_THROWS_AS(backend::pep10::compute_frame_layout({.fn = late_alloc, .module = late_module}, in_memory),
                  std::logic_error);
}
