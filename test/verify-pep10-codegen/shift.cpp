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
#include <vector>
#include "../core/compile/backend/pep10/frame_of.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "selector_fixture.hpp"

namespace {
// Checks a program under 25 random assignments. It shifts a negative value by each count with shl, shr and sar, a
// positive value by a few counts with sar, a constant, and two copies of the negative value that their own results
// overwrite. Then it sums all result words with unequal weights. %m and %n are live across the shifts, and swapping
// them changes the sum. Callers must pass two values of the same width, most significant word first.
void check_wide_shifts(std::vector<u16> negative, const std::vector<u16> &positive, const std::vector<int> &counts,
                       std::string_view constant) {
  const int bytes = 2 * static_cast<int>(negative.size()), width = 8 * bytes;
  const std::string cls = fmt::format("i{}", width);
  std::vector<u16> mem = std::move(negative);
  mem.insert(mem.end(), positive.begin(), positive.end());
  mem.insert(mem.end(), {0x5A80, 0xA57F});

  std::string body;
  int stored = 0;
  const auto add_shift = [&](std::string_view result, std::string_view shift) {
    body += fmt::format("  {0} = {1} : ({2}, i16) -> {2}\n  store.{2} {0}, @res+{3} : ({2}, i16) -> ()\n", result,
                        shift, cls, stored);
    stored += bytes;
  };
  for (const std::string_view op : {"shl", "shr", "sar"})
    for (const int count : counts) add_shift("%r", fmt::format("{} %a, {}", op, count));
  for (const int count : {3, 17, width - 1}) add_shift("%r", fmt::format("sar %p, {}", count));
  add_shift("%r", fmt::format("sar {}, 9", constant));
  body += fmt::format("  %x = copy %a : ({0}) -> {0}\n  %y = copy %a : ({0}) -> {0}\n", cls);
  add_shift("%x", "shl %x, 5");
  add_shift("%x", "shl %x, 21");
  add_shift("%y", "sar %y, 5");
  add_shift("%y", "shr %y, 21");

  std::string globals, data = "main:    CALL    f\n         RET\n";
  std::string_view label = "mem:";
  for (const u16 word : mem) {
    globals += fmt::format("{}i16 {}", globals.empty() ? "" : ", ", static_cast<i16>(word));
    data += fmt::format("{:9}.WORD   0x{:04X}\n", label, word);
    label = "";
  }
  data += fmt::format("res:     .BLOCK  {}\n", stored);

  const std::string il = fmt::format(R"(@mem = global <{{ {0} }}>
@res = global <{{ [{1} x i8] zeroinitializer }}>
define @f() -> i16 {{
^start:
  %a = load @mem : (i16) -> {2}
  %p = load @mem+{3} : (i16) -> {2}
  %m = load @mem+{4} : (i16) -> i16
  %n = load @mem+{5} : (i16) -> i16
{6}  %i = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %at = add @res, %i : (i16, i16) -> i16
  %v = load %at : (i16) -> i16
  %d = add %s, %s : (i16, i16) -> i16
  %s = add %d, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %i = add %i, 2 : (i16, i16) -> i16
  brif cmp.ne %i, {1} : (i16, i16), ^sum, ^done

^done:
  %s = sub %s, %m : (i16, i16) -> i16
  %s = add %s, %n : (i16, i16) -> i16
  ret %s
}}
define @main() -> i16 {{
^start:
  %r = call @f() : () -> i16
  ret %r
}}
)",
                                     globals, stored, cls, bytes, 2 * bytes, 2 * bytes + 2, body);
  check_random_assignments(il, data, 25);
}
} // namespace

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

TEST_CASE("Pep/10 wide shift selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  std::vector<int> counts;
  for (int count = 0; count < 32; ++count) counts.push_back(count);
  check_wide_shifts({0xB3A5, 0x6C9E}, {0x5A3C, 0x96E1}, counts, "-19088744");

  // place_pair_shift() reverses above 8, so test 8 and 9, and also 0, 1 and 15, after each number of whole words from 0
  // to 3.
  counts.clear();
  for (int word_shift = 0; word_shift < 4; ++word_shift)
    for (const int bit_shift : {0, 1, 8, 9, 15}) counts.push_back(16 * word_shift + bit_shift);
  check_wide_shifts({0x8AD0, 0x1234, 0xC765, 0x5678}, {0x4567, 0x89AB, 0xCDEF, 0x0123}, counts, "-81985529216486896");

  // With every value in a slot, selects LDWr, ASLr, LDWr, ROLr, NEGr and two STWr for sar by 31, and LDBr, STWr, LDWr
  // and STWr for shr by 24.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%p: i16) -> i16 {
^start:
  %a = load %p : (i16) -> i32
  %x = sar %a, 31 : (i32, i16) -> i32
  %y = shr %a, 24 : (i32, i16) -> i32
  %t = trunc %x : (i32) -> i16
  %u = trunc %y : (i32) -> i16
  %r = add %t, %u : (i16, i16) -> i16
  ret %r
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 1}) == 15);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 12);
}
