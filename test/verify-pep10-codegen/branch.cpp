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
#include "core/compile/ir_ssa/predicate.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 branch selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // -32768 is below 1 as a signed value and above it as an unsigned one.
  constexpr std::string_view main_il = R"(define @main() -> i16 {
^start:
  %r = call @f(-32768, 1) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    1,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0x8000,i
         CALL    f
         ADDSP   2,i
         RET
)";

  // Each block ^cN triples %r and adds 1 if its comparison holds. Since 3 is odd, one wrong branch always changes the
  // result. %a, %b and %r stay live, so comparing values in memory can require pushing A. In alternate blocks, the true
  // target is next in layout order.
  using enum ssa::Predicate;
  constexpr std::array predicates{Eq, Ne, Slt, Sle, Sgt, Sge, Ult, Ule, Ugt, Uge};
  constexpr std::array<std::pair<std::string_view, std::string_view>, 4> operands{
      {{"%a", "%b"}, {"%b", "%a"}, {"%a", "%a"}, {"%a", "0"}}};
  std::string compares = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
  jump ^c0
)";
  // The second program triples %r and adds the 0 or 1 of each cmp.
  std::string cmp_program = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
)";
  u32 count = 0;
  for (const ssa::Predicate predicate : predicates)
    for (const auto &[left, right] : operands) {
      const auto taken = fmt::format("^y{}:\n  %r = add %r, 1 : (i16, i16) -> i16\n  jump ^c{}\n", count, count + 1);
      const auto skipped = fmt::format("^n{}:\n  jump ^c{}\n", count, count + 1);
      compares += fmt::format(R"(^c{0}:
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  brif cmp.{1} {2}, {3} : (i16, i16), ^y{0}, ^n{0}
{4}{5})",
                              count, ssa::predicate_name(predicate), left, right, count % 2 ? skipped : taken,
                              count % 2 ? taken : skipped);
      cmp_program += fmt::format(R"(  %v{0} = cmp.{1} {2}, {3} : (i16, i16) -> i16
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  %r = add %r, %v{0} : (i16, i16) -> i16
)",
                                 count, ssa::predicate_name(predicate), left, right);
      ++count;
    }
  compares += fmt::format(R"(^c{}:
  %u = add %r, %a : (i16, i16) -> i16
  %s = add %u, %b : (i16, i16) -> i16
  ret %s
}}
)",
                          count);
  check_random_assignments(compares + std::string(main_il), caller);
  // Also cover a cmp that overwrites its own operand, and a cmp of a slot address.
  cmp_program += R"(  %t = copy %a : (i16) -> i16
  %t = cmp.slt %t, %b : (i16, i16) -> i16
  %arr = alloc 2 {align = 2} : (i16) -> i16
  %p = add %arr, %a : (i16, i16) -> i16
  %w = cmp.ne %arr, %p : (i16, i16) -> i16
  %s = add %r, %r : (i16, i16) -> i16
  %r = add %s, %r : (i16, i16) -> i16
  %r = add %r, %t : (i16, i16) -> i16
  %u = add %r, %r : (i16, i16) -> i16
  %r = add %u, %r : (i16, i16) -> i16
  %r = add %r, %w : (i16, i16) -> i16
  %r = add %r, %a : (i16, i16) -> i16
  %r = add %r, %b : (i16, i16) -> i16
  ret %r
}
)";
  check_random_assignments(cmp_program + std::string(main_il), caller);

  // The first loop fills an array through %p, and the second sums it through %q. The first comparison has the array's
  // end, a slot address, on the left, and the second has it on the right.
  constexpr std::string_view loops = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %arr = alloc 8 {align = 2} : (i16) -> i16
  %end = add %arr, 8 : (i16, i16) -> i16
  %p = copy %arr : (i16) -> i16
  %v = copy %a : (i16) -> i16
  jump ^fill

^fill:
  store %v, %p : (i16, i16) -> ()
  %v = add %v, %b : (i16, i16) -> i16
  %p = add %p, 2 : (i16, i16) -> i16
  brif cmp.ugt %end, %p : (i16, i16), ^fill, ^filled

^filled:
  %q = copy %arr : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %e = load %q : (i16) -> i16
  %s = add %s, %e : (i16, i16) -> i16
  %q = add %q, 2 : (i16, i16) -> i16
  brif cmp.ult %q, %end : (i16, i16), ^sum, ^done

^done:
  ret %s
}
)";
  check_random_assignments(std::string(loops) + std::string(main_il), caller);

  // 65536 is nonzero although its low word is 0.
  constexpr std::string_view conditions = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %zero = sub %a, %a : (i16, i16) -> i16
  brif %zero, ^wrong, ^nonzero

^nonzero:
  brif %a, ^constant, ^wrong

^constant:
  brif 65536, ^done, ^wrong

^done:
  ret %b

^wrong:
  ret 0
}
)";
  check_random_assignments(std::string(conditions) + std::string(main_il), caller);

  // %i counts from -4 to 6 by %k, passing below and above the cases of both switches. Each iteration triples %r, and
  // each case block adds its own number, so one wrong target always changes the result.
  std::string switches = R"(define @f(%i: i16, %k: i16) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
  jump ^loop

^loop:
  %t = add %r, %r : (i16, i16) -> i16
  %r = add %t, %r : (i16, i16) -> i16
  switch %i, ^c0, [65534: ^c1, -1: ^c2, 1: ^c3, 2: ^c4]

^second:
  switch %i, ^c5, [0: ^c6, 1: ^c7, 3: ^c8, 4: ^c9]

^latch:
  %i = add %i, %k : (i16, i16) -> i16
  brif cmp.sle %i, 6 : (i16, i16), ^loop, ^done

^done:
  ret %r
)";
  for (u32 block = 0; block < 10; ++block)
    switches += fmt::format("^c{}:\n  %r = add %r, {} : (i16, i16) -> i16\n  jump ^{}\n", block, block + 1,
                            block < 5 ? "second" : "latch");
  switches += R"(}
define @main() -> i16 {
^start:
  %r = call @f(-4, 1) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view counter_caller = R"(main:    LDWA    1,i
         SUBSP   2,i
         STWA    0,s
         LDWA    -4,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(switches, counter_caller);

  // With every value in memory, a switch takes 16 bytes and 2 per table entry.
  ssa::Module module;
  support::SourceFileTable sources;
  parse_module("form tac\n" + switches, module, sources);
  const ssa::Function &fn = *module.functions[0];
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.blocks[1], 2}) == 16 + 2 * 5);
}
