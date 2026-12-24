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

#include <catch/catch.hpp>
#include "../run_pass.hpp"

TEST_CASE("IL address sinking", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // Storing %cold once takes fewer instructions than loading its index in each iteration. A wide access such as %w
  // loads X either way. The call takes %passed as a value.
  CHECK(*run_pass(R"(define @f(%i: i16, %j: i16) -> i16 {
^start:
  %array = alloc 16 {align = 2} : (i16) -> i16
  %field = add %array, 2 : (i16, i16) -> i16
  %cold = add %array, %j : (i16, i16) -> i16
  %wide = add %array, %i : (i16, i16) -> i16
  %passed = add %array, %j : (i16, i16) -> i16
  call @g(%passed) : (i16) -> ()
  jump ^loop(%i)

^loop(%n: i16):
  %hot = add %n, %field : (i16, i16) -> i16
  %next = add %hot, 4 : (i16, i16) -> i16
  %x = load %hot : (i16) -> i16
  store %x, %next : (i16, i16) -> ()
  %y = load %cold : (i16) -> i16
  store %y, %passed : (i16, i16) -> ()
  %w = load %wide : (i16) -> i32
  %more = cmp.slt %y, %j : (i16, i16) -> i16
  brif %more, ^loop(%y), ^done

^done:
  store %y, %hot : (i16, i16) -> ()
  ret %x
}
)",
                  pepp::tc::Pass::SinkAddresses)
             .text == R"(define @f(%i: i16, %j: i16) -> i16 {
^start:
  %array = alloc 16 {align = 2} : (i16) -> i16
  %field = add %array, 2 : (i16, i16) -> i16
  %cold = add %array, %j : (i16, i16) -> i16
  %passed = add %array, %j : (i16, i16) -> i16
  call @g(%passed) : (i16) -> ()
  jump ^loop(%i)

^loop(%n: i16):
  %0 = add %array, 2 : (i16, i16) -> i16
  %1 = add %0, %n : (i16, i16) -> i16
  %x = load %1 : (i16) -> i16
  %2 = add %array, 6 : (i16, i16) -> i16
  %3 = add %2, %n : (i16, i16) -> i16
  store %x, %3 : (i16, i16) -> ()
  %y = load %cold : (i16) -> i16
  store %y, %passed : (i16, i16) -> ()
  %4 = add %array, %i : (i16, i16) -> i16
  %w = load %4 : (i16) -> i32
  %more = cmp.slt %y, %j : (i16, i16) -> i16
  brif %more, ^loop(%y), ^done

^done:
  %5 = add %array, 2 : (i16, i16) -> i16
  %6 = add %5, %n : (i16, i16) -> i16
  store %y, %6 : (i16, i16) -> ()
  ret %x
}
)");
}
