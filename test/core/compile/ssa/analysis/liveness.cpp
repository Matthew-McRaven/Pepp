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
#include <string_view>
#include "../parse_function.hpp"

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
}
