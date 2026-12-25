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

#include "core/compile/ir_ssa/analysis/global_schedule.hpp"
#include <catch/catch.hpp>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include "../parse_function.hpp"

TEST_CASE("IL global schedule", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;

  // Parses one function and maps each temporary's name to the name of its chosen block, or to an empty string if the
  // temporary has no block.
  const auto schedule = [](std::string_view text) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    const Function &fn = parse_function(text, module, sources);
    const ControlFlowGraph cfg(fn);
    const GlobalSchedule gcm(fn, cfg, DominatorTree(fn, cfg), LoopInfo(fn, cfg), UseDefLists(fn));
    std::map<std::string, std::string> ret;
    for (u32 i = 1; i < fn.tmps.size(); ++i) {
      const Block *block = gcm.block_of(TmpID{i});
      ret.emplace(module.names.text(fn.tmps[i].name), block ? module.names.text(block->name) : "");
    }
    return ret;
  };

  // The definition of %t in ^a does not dominate the use in ^b, so %t moves to the nearest common dominator of both
  // uses. %unused stays in ^start with the other parameters of the function.
  CHECK(schedule(R"(define @broken(%c: i16, %x: i16, %unused: i16) -> i16 {
^start:
  brif %c, ^a, ^b

^a:
  %t = add %x, 1 : (i16, i16) -> i16
  jump ^join(%t)

^b:
  jump ^join(%t)

^join(%r: i16):
  ret %r
}
)") == std::map<std::string, std::string>{
           {"c", "start"}, {"x", "start"}, {"unused", "start"}, {"t", "start"}, {"r", "join"}});

  // Code motion keeps a load, a division by a variable or by -1, and a shift by a variable or by 16 in their blocks. It
  // moves a division by 10 and a shift by 15 out of the loop.
  CHECK(schedule(R"(define @pins(%p: i16, %x: i16, %y: i16) {
^start:
  jump ^loop

^loop:
  %vol = load %p {volatile} : (i16) -> i16
  %plain = load %p : (i16) -> i16
  %var.div = div %x, %y : (i16, i16) -> i16
  %con.div = div %x, 10 : (i16, i16) -> i16
  %neg.div = udiv %x, 65535 : (i16, i16) -> i16
  %in.shift = shl %x, 15 : (i16, i16) -> i16
  %out.shift = shl %x, 16 : (i16, i16) -> i16
  store %plain, %p : (i16, i16) -> ()
  store %var.div, %p : (i16, i16) -> ()
  store %con.div, %p : (i16, i16) -> ()
  store %neg.div, %p : (i16, i16) -> ()
  store %in.shift, %p : (i16, i16) -> ()
  store %out.shift, %p : (i16, i16) -> ()
  %ok = cmp.ult %y, 16 : (i16, i16) -> i16
  brif %ok, ^shift, ^latch

^shift:
  %guarded = sar %x, %y : (i16, i16) -> i16
  store %guarded, %p : (i16, i16) -> ()
  jump ^latch

^latch:
  brif %ok, ^loop, ^done

^done:
  ret
}
)") == std::map<std::string, std::string>{{"p", "start"},
                                          {"x", "start"},
                                          {"y", "start"},
                                          {"vol", "loop"},
                                          {"plain", "loop"},
                                          {"var.div", "loop"},
                                          {"con.div", "start"},
                                          {"neg.div", "loop"},
                                          {"in.shift", "start"},
                                          {"out.shift", "loop"},
                                          {"ok", "start"},
                                          {"guarded", "shift"}});

  // Code motion removes a value passed only to an unused parameter, an unused load with its address, and %spin, whose
  // only reader is its own back edge. The back edge passes %i.1 to the unused %unread before the used %i, so a use
  // search must read past the first argument.
  CHECK(schedule(R"(define @unused(%p: i16, %n: i16) {
^start:
  %wasted = mul %n, 3 : (i16, i16) -> i16
  jump ^loop(%wasted, 0, 0)

^loop(%unread: i16, %i: i16, %spin: i16):
  %lone.addr = add %p, 4 : (i16, i16) -> i16
  %lone = load %lone.addr : (i16) -> i16
  %vol.addr = add %p, 2 : (i16, i16) -> i16
  %vol = load %vol.addr {volatile} : (i16) -> i16
  store %i, %p : (i16, i16) -> ()
  %spin.1 = add %spin, 1 : (i16, i16) -> i16
  %i.1 = add %i, 1 : (i16, i16) -> i16
  brif %n, ^loop(%i.1, %i.1, %spin.1), ^done

^done:
  ret
}
)") == std::map<std::string, std::string>{{"p", "start"},
                                          {"n", "start"},
                                          {"wasted", ""},
                                          {"unread", ""},
                                          {"i", "loop"},
                                          {"spin", ""},
                                          {"lone.addr", ""},
                                          {"lone", ""},
                                          {"vol", "loop"},
                                          {"spin.1", ""},
                                          {"vol.addr", "start"},
                                          {"i.1", "loop"}});

  // Each operand of %s is a load pinned in its own branch, so no block has both.
  CHECK_THROWS_AS(schedule(R"(define @split(%c: i16, %p: i16) -> i16 {
^start:
  brif %c, ^a, ^b

^a:
  %l = load %p : (i16) -> i16
  jump ^join

^b:
  %m = load %p : (i16) -> i16
  jump ^join

^join:
  %s = add %l, %m : (i16, i16) -> i16
  ret %s
}
)"),
                  std::logic_error);
  CHECK_THROWS_AS(schedule("define @unreachable() {\n^start:\n  ret\n\n^dead:\n  ret\n}\n"), std::logic_error);
}
