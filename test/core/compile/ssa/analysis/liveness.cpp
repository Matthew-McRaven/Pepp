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
#include <array>
#include <catch/catch.hpp>
#include <initializer_list>
#include <ranges>
#include <string>
#include <vector>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "fmt/ranges.h"

TEST_CASE("IL liveness", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block({});
  Block *header = builder.new_block({});
  Block *body = builder.new_block({});
  Block *done = builder.new_block({});
  // The loop carries i and reads limit. Only done reads scale, and killed dies at the jump into the loop.
  const Ref killed = builder.new_tmp(ValueClass::I16);
  const Ref limit = builder.new_tmp(ValueClass::I16);
  const Ref scale = builder.new_tmp(ValueClass::F64);
  const Ref i = builder.append_block_param(header, ValueClass::I16);
  const Ref cond = builder.new_tmp(ValueClass::I16);
  const Ref next = builder.new_tmp(ValueClass::I16);
  const auto add = [&](Ref to, Ref lhs, Ref rhs) {
    builder.place({Op::Add, fn.tmps[to.index].cls, to, {lhs, rhs}});
  };

  builder.switch_to_block(start);
  add(killed, zero_con, zero_con);
  add(limit, zero_con, zero_con);
  add(scale, undef, undef);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{header, {killed}}}});
  builder.switch_to_block(header);
  add(cond, i, limit);
  builder.place_jump({JumpOp::Brif, cond, {BlockCall{body}, BlockCall{done}}});
  builder.switch_to_block(body);
  add(next, i, i);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{header, {next}}}});
  std::array<Ref, 2> passed{scale, i};
  std::array params{AbiParam{{Encoding::Float, 64}}, AbiParam{{Encoding::Bits, 16}}};
  const Ref call = builder.new_call_site({.args = passed, .signature = {.params = params}});
  builder.switch_to_block(done);
  builder.place({Op::Call, ValueClass::None, {}, {zero_con, call}});
  builder.place_jump({JumpOp::Ret});

  const Liveness liveness(fn, ControlFlowGraph(fn));
  const auto set_of = [&](std::initializer_list<Ref> refs) {
    pepp::bts::DynamicBitset ret(fn.tmps.size());
    for (const Ref ref : refs) ret.set(ref.index);
    return ret;
  };
  CHECK(liveness.live_in(start) == set_of({}));
  CHECK(liveness.live_out(start) == set_of({killed, limit, scale}));
  CHECK(liveness.live_in(header) == set_of({limit, scale, i}));
  CHECK(liveness.live_out(header) == set_of({limit, scale, i}));
  CHECK(liveness.live_in(body) == set_of({limit, scale, i}));
  CHECK(liveness.live_out(body) == set_of({limit, scale, next}));
  CHECK(liveness.live_in(done) == set_of({scale, i}));
  CHECK(liveness.live_out(done) == set_of({}));

  CHECK(liveness.max_pressure(header).integer == 3);
  CHECK(liveness.max_pressure(header).floating == 1);
  CHECK(liveness.max_pressure(done).integer == 1);

  // Check the live temporaries after each instruction and jump of a loop in TAC. One instruction reads and writes %i,
  // nothing reads %unused, %more dies at the brif, and the ret after the loop reads %k. `%i = add %i, 1` comes second
  // in ^loop, so the set after the first instruction shows that %i is live before the write.
  Module module;
  pepp::tc::support::SourceFileTable sources;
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
                                           module, sources);
  const InstructionLiveness instruction_liveness(loop_fn, Liveness(loop_fn, ControlFlowGraph(loop_fn)));
  const auto names = tmp_names(loop_fn, module);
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
