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

#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../core/compile/backend/pep10/frame_of.hpp"
#include "../core/compile/backend/pep10/run_main.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 instruction selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  check_main(R"(define @main() -> i16 {
^start:
  ret 5
}
)");
  // The alloc gives the function a frame, so the prologue and epilogue adjust SP.
  check_main(R"(define @main() -> i16 {
^start:
  %x = alloc 4 {align = 2} : (i16) -> i16
  ret -3
}
)");

  // %e and %g exist only to keep %a and %b live past the copy to %d.
  constexpr std::string_view moves = R"(define @f(%a: i16, %b: i16, %c: i16) -> i16 {{
^start:
  %d = copy %c : (i16) -> i16
  %e = copy %a : (i16) -> i16
  %g = copy %b : (i16) -> i16
  ret {}
}}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   4,i
         LDWA    0x5A79,i
         STWA    0,s
         LDWA    0x9BCD,i
         STWA    2,s
         LDWA    0x1234,i
         CALL    f
         ADDSP   4,i
         RET
)";
  constexpr ralloc::RegisterID a = backend::pep10::register_a, x = backend::pep10::register_x, none{};
  // TmpID 0 is unused, and %a, %b, %c, %d, %e and %g follow. Under the first assignment, both registers hold live
  // values at the copy of %c.
  const std::array<std::vector<ralloc::RegisterID>, 3> assignments{{
      {none, x, a, none, none, none, none},
      {none, none, none, none, none, none, none},
      {none, a, none, none, x, none, none},
  }};
  constexpr std::array<std::pair<std::string_view, u16>, 3> returns{{{"%a", 0x1234}, {"%b", 0x5A79}, {"%d", 0x9BCD}}};
  for (const auto &[returned, expected] : returns) {
    ssa::Module module;
    support::SourceFileTable sources;
    const ssa::Function &fn = parse_function(fmt::format(fmt::runtime(moves), returned), module, sources);
    for (std::size_t i = 0; i < assignments.size(); ++i) {
      CAPTURE(returned, i);
      const auto source = std::string(caller) + select_source(fn, module, {assignments[i]});
      CHECK(run_main(source).a == expected);
    }
  }

  // Price the copy to %d with A and X live, then with every value in memory.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(fmt::format(fmt::runtime(moves), "%d"), module, sources);
  SelectorFixture fixture(fn, module);
  ralloc::RegisterAssignment assignment{assignments[0]};
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  const ssa::InsSite copy{fn.start(), 0};
  // The copy selects SUBSP, STWA, LDWA, STWA, LDWA and ADDSP, since A must be saved.
  CHECK(selector.size_in_bytes(copy) == 18);
  assignment = in_memory(fn);
  // The copy selects LDWA and STWA.
  CHECK(selector.size_in_bytes(copy) == 6);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 arithmetic selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // %y subtracts a temporary from itself, and %w puts the all-ones constant on the left.
  constexpr std::string_view il = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = add %a, %b : (i16, i16) -> i16
  %d = sub %s, %b : (i16, i16) -> i16
  %e = sub %b, %d : (i16, i16) -> i16
  %k = sub 1000, %e : (i16, i16) -> i16
  %n = neg %k : (i16) -> i16
  %m = and %n, 4080 : (i16, i16) -> i16
  %o = or %m, %a : (i16, i16) -> i16
  %x = xor %o, %s : (i16, i16) -> i16
  %t = xor %x, -1 : (i16, i16) -> i16
  %z = add %t, %t : (i16, i16) -> i16
  %y = sub %z, %z : (i16, i16) -> i16
  %u = sub undef, %z : (i16, i16) -> i16
  %v = add %u, %y : (i16, i16) -> i16
  %w = xor -1, %v : (i16, i16) -> i16
  %r = add %w, undef : (i16, i16) -> i16
  ret %r
}
define @main() -> i16 {
^start:
  %r = call @f(4660, 23161) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0x5A79,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0x1234,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);
}
