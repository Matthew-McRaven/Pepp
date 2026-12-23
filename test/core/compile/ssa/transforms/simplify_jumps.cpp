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
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL jump simplification", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto rewrite = [](std::string_view text) {
    return *run_pass(text, pepp::tc::Pass::SimplifyJumps, {pepp::tc::Pass::BuildSSA, pepp::tc::Pass::BuildTAC}).text;
  };

  // ^a and ^b are a chain of empty blocks, and ^x and ^y a cycle. ^work has an instruction and ^done ends in ret, so
  // neither is empty.
  CHECK(rewrite(R"(define @f(%c: i32) -> i32 {
^start:
  brif %c, ^a, ^x

^a:
  jump ^b

^b:
  jump ^work

^work:
  %c = add %c, 1 : (i32, i32) -> i32
  jump ^done

^done:
  ret %c

^x:
  jump ^y

^y:
  jump ^x
}
)") == R"(define @f(%c: i32) -> i32 {
^start:
  brif %c, ^work, ^y

^work:
  %c = add %c, 1 : (i32, i32) -> i32
  jump ^done

^done:
  ret %c

^y:
  jump ^y
}
)");

  // Covers a brif and a switch whose targets all lead to one block.
  CHECK(rewrite(R"(define @g(%c: i32) -> i32 {
^start:
  brif %c, ^a, ^body

^a:
  jump ^body

^body:
  %c = add %c, 1 : (i32, i32) -> i32
  switch %c, ^b, [1: ^end]

^b:
  jump ^end

^end:
  ret %c
}
)") == R"(define @g(%c: i32) -> i32 {
^start:
  jump ^body

^body:
  %c = add %c, 1 : (i32, i32) -> i32
  jump ^end

^end:
  ret %c
}
)");
}
