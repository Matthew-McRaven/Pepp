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
#include "core/compile/backend/pep10/target.hpp"
#include "core/compile/ir_tac/predicate.hpp"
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
  using enum tac::Predicate;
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
  for (const tac::Predicate predicate : predicates)
    for (const auto &[left, right] : operands) {
      const auto taken = fmt::format("^y{}:\n  %r = add %r, 1 : (i16, i16) -> i16\n  jump ^c{}\n", count, count + 1);
      const auto skipped = fmt::format("^n{}:\n  jump ^c{}\n", count, count + 1);
      compares += fmt::format(R"(^c{0}:
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  brif cmp.{1} {2}, {3} : (i16, i16), ^y{0}, ^n{0}
{4}{5})",
                              count, tac::predicate_name(predicate), left, right, count % 2 ? skipped : taken,
                              count % 2 ? taken : skipped);
      cmp_program += fmt::format(R"(  %v{0} = cmp.{1} {2}, {3} : (i16, i16) -> i16
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  %r = add %r, %v{0} : (i16, i16) -> i16
)",
                                 count, tac::predicate_name(predicate), left, right);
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

  // 65536 is nonzero although its low word is 0. After rotation, ^count is next to neither of its targets.
  constexpr std::string_view conditions = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %zero = sub %a, %a : (i16, i16) -> i16
  %i = copy 0 : (i16) -> i16
  brif %zero, ^wrong, ^nonzero

^nonzero:
  brif %a, ^constant, ^wrong

^constant:
  brif 65536, ^count, ^wrong

^count:
  brif cmp.sge %i, 3 : (i16, i16), ^done, ^step

^step:
  %i = add %i, 1 : (i16, i16) -> i16
  jump ^count

^wrong:
  ret 0

^done:
  %r = add %b, %i : (i16, i16) -> i16
  ret %r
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
}

TEST_CASE("Pep/10 switch with X live",
          "[scope:core][scope:core.compile][scope:core.compile.backend][kind:int][arch:pep10]") {
  constexpr std::string_view il = R"(form out_of_ssa
define @f(%i: i16, %r: i16) -> i16 {
^start:
  switch %i, ^a, [0: ^b, 1: ^a, 2: ^b, 3: ^a]
^a:
  ret %r
^b:
  ret %i
}
)";
  tac::Module module;
  support::SourceFileTable sources;
  const tac::Function &fn = parse_function(il, module, sources);
  regalloc::RegisterAssignment assignment = in_memory(fn);
  assignment.registers[fn.entry()->params.at(1).value] = backend::pep10::register_x;
  const auto ctx = select_code(fn, module, assignment);

  // The CFA offsets of each RET and the next instruction, with 0 if no instruction follows.
  std::vector<std::pair<u16, u16>> offsets;
  bool after_return = false;
  for (const MachineIR *line : ctx->lines()) {
    const auto *instruction = as_instruction<backend::pep10::Pep10Target>(*line);
    if (!instruction) continue;
    if (after_return) offsets.back().second = instruction->cfa_offset;
    after_return = instruction->instruction.row->behavior == pep::SharedOpBehavior::RET;
    if (after_return) offsets.emplace_back(instruction->cfa_offset, 0);
  }
  // The frame holds %i in 2 bytes. The first RET pops the address of ^a or ^b.
  CHECK(offsets == std::vector<std::pair<u16, u16>>{{6, 4}, {2, 4}, {2, 0}});
}
