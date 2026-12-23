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

#include "core/compile/ir_ssa/analysis/known_widths.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <string_view>
#include <utility>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

TEST_CASE("IL known widths", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Module module;
  pepp::tc::support::SourceFileTable sources;
  // Both edges pass %narrow a value of 8 active bits, and %grow counts up.
  const Function &fn =
      parse_function(R"(define @f(%p: i16, %n: i16, %q: i32, %w: i64, %s8param: s8, %u8param: u8) -> i16 {
^start:
  %u8 = load.u8 %p : (i16) -> i16
  %s8 = load.s8 %p : (i16) -> i16
  %copy = copy %u8 : (i16) -> i16
  %undefined = copy undef : (i16) -> i16
  %zero = copy 0 : (i16) -> i16
  %minus = copy -1 : (i16) -> i16
  %min = copy -32768 : (i16) -> i16
  %wide = copy -1 : (i64) -> i64
  %lt = cmp.slt %n, 10 : (i16, i16) -> i16
  %neg = neg %u8 : (i16) -> i16
  %and = and %n, 15 : (i16, i16) -> i16
  %or = or %u8, %s8 : (i16, i16) -> i16
  %xor = xor %u8, 256 : (i16, i16) -> i16
  %add = add %u8, %u8 : (i16, i16) -> i16
  %carry = add %wide, 1 : (i64, i64) -> i64
  %sub = sub %u8, %u8 : (i16, i16) -> i16
  %mul = mul %u8, 3 : (i16, i16) -> i16
  %shl = shl %u8, 4 : (i16, i16) -> i16
  %shl15 = shl %u8, 15 : (i16, i16) -> i16
  %shr = shr %n, 12 : (i16, i16) -> i16
  %shr0 = shr %n, 0 : (i16, i16) -> i16
  %shr63 = shr %w, 63 : (i64, i16) -> i64
  %sar = sar %s8, 4 : (i16, i16) -> i16
  %saru = sar %u8, 4 : (i16, i16) -> i16
  %udiv = udiv %u8, 10 : (i16, i16) -> i16
  %udivtop = udiv %n, -32768 : (i16, i16) -> i16
  %div = div %s8, 4 : (i16, i16) -> i16
  %div1 = div %u8, 1 : (i16, i16) -> i16
  %divtop = div %u8, -32768 : (i16, i16) -> i16
  %urem = urem %n, 100 : (i16, i16) -> i16
  %rem = rem %n, 10 : (i16, i16) -> i16
  %remu = rem %u8, 10 : (i16, i16) -> i16
  %zext = ext.u16 %u8 : (i16) -> i32
  %sext = ext.s8 %n : (i16) -> i16
  %sextu = ext.s16 %u8 : (i16) -> i32
  %sexts = ext.s16 %s8 : (i16) -> i32
  %trunc = trunc %q : (i32) -> i16
  %truncu = trunc %zext : (i32) -> i16
  %called = call %p() : () -> s8
  jump ^loop(%u8, %u8)

^loop(%narrow: i16, %grow: i16):
  %kept = and %narrow, %n : (i16, i16) -> i16
  %next = add %grow, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%kept, %next), ^done

^done:
  ret %n
}
)",
                     module, sources);
  CHECK(verify(fn, module).empty());
  const ControlFlowGraph cfg(fn);
  const KnownWidths known(fn, cfg);
  const auto names = tmp_names(fn, module);

  // Each row is a temporary with its active and significant bits.
  const std::pair<std::string_view, Widths> expected[]{
      {"n", {16, 16}},    {"u8", {8, 9}},      {"s8", {16, 8}},      {"copy", {8, 9}},    {"undefined", {16, 16}},
      {"zero", {0, 1}},   {"minus", {16, 1}},  {"min", {16, 16}},    {"wide", {64, 1}},   {"lt", {1, 2}},
      {"neg", {16, 16}},  {"and", {4, 5}},     {"or", {16, 9}},      {"xor", {9, 10}},    {"add", {9, 10}},
      {"carry", {64, 3}}, {"sub", {16, 10}},   {"mul", {10, 11}},    {"shl", {12, 13}},   {"shl15", {16, 16}},
      {"shr", {4, 5}},    {"shr0", {16, 16}},  {"shr63", {1, 2}},    {"sar", {16, 4}},    {"saru", {4, 5}},
      {"udiv", {5, 6}},   {"udivtop", {1, 2}}, {"div", {16, 6}},     {"div1", {8, 9}},    {"divtop", {16, 16}},
      {"urem", {7, 8}},   {"rem", {16, 5}},    {"remu", {4, 5}},     {"zext", {8, 9}},    {"sext", {16, 8}},
      {"sextu", {8, 9}},  {"sexts", {32, 8}},  {"trunc", {16, 16}},  {"truncu", {8, 9}},  {"narrow", {8, 9}},
      {"kept", {8, 9}},   {"grow", {16, 16}},  {"s8param", {16, 8}}, {"u8param", {8, 9}}, {"called", {16, 8}},
  };
  for (const auto &[name, widths] : expected) {
    INFO(name);
    const auto found = std::ranges::find(names, name);
    REQUIRE(found != names.end());
    const TmpID id{static_cast<u32>(found - names.begin())};
    CHECK(known.resolve(Ref::tmp(id), fn.tmps[id.value].cls) == widths);
  }
}
