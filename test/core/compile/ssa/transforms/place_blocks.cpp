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

#include "core/compile/ir_ssa/transforms/place_blocks.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL block placement", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Parses one function, runs place_blocks() on it, and returns its printed text.
  const auto rewrite = [](std::string_view text) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    place_blocks(fn);
    CHECK(verify(fn, module).empty());
    CHECK(verify_tac(fn, module).empty());
    return to_string(fn, module, sources);
  };

  // The brif lists the exit first and ^back is last in the text, but ^back has the larger loop weight, so ^back follows
  // ^head. Among equal weights, the then arm and the switch's default come first. ^dead is unreachable.
  CHECK(rewrite(R"(define @f(%c: i32) -> i32 {
^start:
  brif %c, ^then, ^else

^head:
  %c = add %c, 1 : (i32, i32) -> i32
  brif %c, ^done, ^back

^done:
  switch %c, ^default, [1: ^one]

^else:
  jump ^head

^then:
  jump ^head

^one:
  ret 1

^default:
  ret 0

^dead:
  jump ^head

^back:
  jump ^head
}
)") == R"(define @f(%c: i32) -> i32 {
^start:
  brif %c, ^then, ^else

^then:
  jump ^head

^else:
  jump ^head

^head:
  %c = add %c, 1 : (i32, i32) -> i32
  brif %c, ^done, ^back

^back:
  jump ^head

^done:
  switch %c, ^default, [1: ^one]

^default:
  ret 0

^one:
  ret 1
}
)");
}
