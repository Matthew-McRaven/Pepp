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

#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include <catch/catch.hpp>
#include <initializer_list>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "fmt/ranges.h"

TEST_CASE("IL liveness", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // The loop carries %i and reads %limit. Only ^done reads %scale, and %killed dies at the jump into the loop.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  const Function &fn = parse_function(R"(define @f() {
^start:
  %killed = copy 0 : (i16) -> i16
  %limit = copy 0 : (i16) -> i16
  %scale = copy undef : (f64) -> f64
  jump ^header(%killed)

^header(%i: i16):
  %cond = add %i, %limit : (i16, i16) -> i16
  brif %cond, ^body, ^done

^body:
  %next = add %i, %i : (i16, i16) -> i16
  jump ^header(%next)

^done:
  call @g(%scale, %i) : (f64, i16) -> ()
  ret
}
)",
                                      module, sources);
  const Block *start = find_block(fn, module, "start");
  const Block *header = find_block(fn, module, "header");
  const Block *body = find_block(fn, module, "body");
  const Block *done = find_block(fn, module, "done");

  const Liveness liveness(fn, ControlFlowGraph(fn));
  const auto set_of = [&](std::initializer_list<std::string_view> names) {
    pepp::bts::DynamicBitset ret(fn.tmps.size());
    for (const std::string_view name : names) ret.set(find_tmp(fn, module, name).value);
    return ret;
  };
  CHECK(liveness.live_in(start) == set_of({}));
  CHECK(liveness.live_out(start) == set_of({"killed", "limit", "scale"}));
  CHECK(liveness.live_in(header) == set_of({"limit", "scale", "i"}));
  CHECK(liveness.live_out(header) == set_of({"limit", "scale", "i"}));
  CHECK(liveness.live_in(body) == set_of({"limit", "scale", "i"}));
  CHECK(liveness.live_out(body) == set_of({"limit", "scale", "next"}));
  CHECK(liveness.live_in(done) == set_of({"scale", "i"}));
  CHECK(liveness.live_out(done) == set_of({}));

  CHECK(liveness.max_pressure(header).integer == 3);
  CHECK(liveness.max_pressure(header).floating == 1);
  CHECK(liveness.max_pressure(done).integer == 1);

  // `%i = add %i, 1` comes second in ^loop, so the set after the first instruction shows %i live before the write.
  Module loop_module;
  const Function &loop_fn = parse_function(R"(define @f(%n: i32) -> i32 {
^start:
  %k = copy 7 : (i32) -> i32
  %i = copy 0 : (i32) -> i32
  jump ^loop

^loop:
  %unused = add %i, %n : (i32, i32) -> i32
  %i = add %i, 1 : (i32, i32) -> i32
  %more = cmp.slt %i, %n : (i32, i32) -> i32
  brif %more, ^loop, ^done

^done:
  ret %k
}
)",
                                           loop_module, sources);
  const InstructionLiveness instruction_liveness(loop_fn, Liveness(loop_fn, ControlFlowGraph(loop_fn)));
  const auto names = tmp_names(loop_fn, loop_module);
  const auto name_of = [&](TmpID tmp) { return names[tmp.value]; };
  std::vector<std::string> live_sets;
  for (const Block *block : loop_fn.blocks)
    for (u32 index = 0; index <= block->ins.size(); ++index) {
      const auto live = instruction_liveness.live_after({block, index}) | std::views::transform(name_of);
      live_sets.push_back(fmt::format("{}", fmt::join(live, " ")));
    }
  // The expected sets are in layout order, three for ^start, four for ^loop and one for ^done.
  CHECK(live_sets == std::vector<std::string>{"n k", "n k i", "n k i", "n k i", "n k i", "n k i more", "n k i", ""});
}
