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
#include <fmt/format.h>
#include <string>
#include <string_view>
#include "../core/compile/backend/pep10/frame_of.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 shift selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f shifts %a, which is negative and live throughout, by each count from 0 to 15 with shl, shr and sar, and the
  // positive %b by a few counts. It also shifts a constant, and %c, which dies at its shift. Each result has a
  // different weight in %s.
  std::string il = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = copy 0 : (i16) -> i16
  %c = add %a, %b : (i16, i16) -> i16
)";
  const auto add_shift = [&il](std::string_view shift) {
    il += fmt::format(R"(  %r = {} : (i16, i16) -> i16
  %d = add %s, %s : (i16, i16) -> i16
  %s = add %d, %s : (i16, i16) -> i16
  %s = add %s, %r : (i16, i16) -> i16
)",
                      shift);
  };
  add_shift("shr %c, 10");
  for (const std::string_view op : {"shl", "shr", "sar"})
    for (int count = 0; count < 16; ++count) add_shift(fmt::format("{} %a, {}", op, count));
  for (const std::string_view shift :
       {"shl %b, 3", "shl %b, 12", "shr %b, 8", "shr %b, 13", "sar %b, 2", "sar %b, 15", "shr -21555, 9"})
    add_shift(shift);
  il += R"(  %s = add %s, %a : (i16, i16) -> i16
  ret %s
}
define @main() -> i16 {
^start:
  %r = call @f(-21555, 23205) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   2,i
         LDWA    0x5AA5,i
         STWA    0,s
         LDWA    0xABCD,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);

  // With every value in a slot, selects LDWr, two RORr, ANDr and STWr for shl by 15, LDBr and STWr for shr by 8, and
  // nothing for shl by 16.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%a: i16) -> i16 {
^start:
  %x = shl %a, 15 : (i16, i16) -> i16
  %y = shr %a, 8 : (i16, i16) -> i16
  %z = shl %a, 16 : (i16, i16) -> i16
  %t = add %x, %y : (i16, i16) -> i16
  %u = add %t, %z : (i16, i16) -> i16
  ret %u
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 0}) == 3 + 5 + 3);
  CHECK(selector.size_in_bytes({fn.start(), 1}) == 3 + 3);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 0);
}
