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

#include "core/compile/ir_tac/transforms/sroa.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::tac;

pepp::tc::remarks::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::SROA, TACForm::NonSSA);
}

// A body for a function with the 4-byte locals %s and %t, and the counts expected from it.
struct Row {
  std::string_view body;
  u64 slots_split = 0, blits_split = 0;
};
} // namespace

TEST_CASE("IL scalar replacement of aggregates chooses the locals to split",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      // promote rejects the store through %c, so sroa splits %s.
      {.body = "%c = copy %s : (i16) -> i16 store %v, %c : (i16, i16) -> ()", .slots_split = 1},
      // The blit from %s to %t carries the field of %t back to %s.
      {.body = "blit %p, %s {size = 4} : (i16, i16) -> () blit %s, %t {size = 4} : (i16, i16) -> () "
               "%t2 = add %t, 2 : (i16, i16) -> i16 store %v, %t2 : (i16, i16) -> ()",
       .slots_split = 2,
       .blits_split = 2},
      // The field of %u reaches %t on the second round over the blits.
      {.body = "%u = alloc 4 {align = 2} : (i16) -> i16 blit %s, %t {size = 4} : (i16, i16) -> () "
               "blit %u, %s {size = 4} : (i16, i16) -> () %u2 = add %u, 2 : (i16, i16) -> i16 "
               "store %v, %u2 : (i16, i16) -> ()",
       .slots_split = 3,
       .blits_split = 2},
      // sroa leaves %s, loaded only at its own address, for promote.
      {.body = "%x = load %s : (i16) -> i16"},
      // Adding to %o before its alloc makes %o escape.
      {.body = "%a = add %o, 2 : (i16, i16) -> i16 %o = alloc 4 {align = 2} : (i16) -> i16 "
               "store %v, %o : (i16, i16) -> () store %v, %a : (i16, i16) -> ()"},
      {.body = "store 3, %s : (i32, i16) -> () %s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> ()"},
      // The blit ends inside the field at byte 2.
      {.body = "store %v, %s : (i16, i16) -> () %s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () "
               "blit %s, %p {size = 3} : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () call @by(%s) : (i16 {byval = "
               "!pair}) -> ()"},
      {.body = "store %v, %s : (i16, i16) -> () %a = add %s, 4 : (i16, i16) -> i16 "
               "store %v, %a : (i16, i16) -> ()"},
      {.body = "store %v, %s : (i16, i16) -> () %a = sub %s, 2 : (i16, i16) -> i16 "
               "store %v, %a : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 %x = load %s2 {volatile} : (i16) -> i16"},
      // A blit adds no field, so %s has none.
      {.body = "blit %p, %s {size = 4} : (i16, i16) -> () blit %s, %p {size = 4} : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () brif %v, ^returned, ^exit "
               "^returned: ret %s ^exit:"},
  };
  for (const Row &row : rows) {
    INFO(row.body);
    const std::string text = "!pair = { i16, i16 } define @f(%v: i16, %p: i16) -> !pair { ^start: "
                             "%s = alloc 4 {align = 2} : (i16) -> i16 %t = alloc 4 {align = 2} : (i16) -> i16 " +
                             std::string(row.body) + " ret %p }";
    const auto record = rewrite(text);
    CHECK(counter_value(record, SROACounter::SlotsSplit) == row.slots_split);
    CHECK(counter_value(record, SROACounter::BlitsSplit) == row.blits_split);
  }
}

TEST_CASE("IL scalar replacement of aggregates splits blits", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto record = run_case_function("sroa", "fields");
  CHECK(counter_value(record, SROACounter::SlotsSplit) == 3);
  CHECK(counter_value(record, SROACounter::BlitsSplit) == 3);
}
