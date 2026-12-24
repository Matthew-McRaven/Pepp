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

#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <optional>
#include <string_view>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

TEST_CASE("IL base offsets", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Module module;
  pepp::tc::support::SourceFileTable sources;
  const Function &fn = parse_function(R"(!pair = { i16, i16 }
define @f(%n: i16, %rec: i16 {byval = !pair}) -> i16 {
^start:
  %slot = alloc 8 {align = 2} : (i16) -> i16
  %p = add 2, %slot : (i16, i16) -> i16
  %q = add %p, 4 : (i16, i16) -> i16
  %g = copy @sym+8 : (i16) -> i16
  %h = sub %g, 3 : (i16, i16) -> i16
  %k = copy 10 : (i16) -> i16
  %r = add %p, %k : (i16, i16) -> i16
  %w = add %k, 32767 : (i16, i16) -> i16
  %t = copy 1 : (i16) -> i16
  %t = copy 2 : (i16) -> i16
  %u = add %t, 1 : (i16, i16) -> i16
  %v = add %p, %g : (i16, i16) -> i16
  %field = add %rec, 2 : (i16, i16) -> i16
  %made = call @make() : () -> !pair
  %next = add %n, 4 : (i16, i16) -> i16
  %back = sub %next, 6 : (i16, i16) -> i16
  ret %n
}
)",
                                      module, sources);
  CHECK(verify(fn, module).empty());
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const auto names = tmp_names(fn, module);
  const auto id = [&](std::string_view name) {
    const auto found = std::ranges::find(names, name);
    REQUIRE(found != names.end());
    return TmpID{static_cast<u32>(found - names.begin())};
  };
  const auto find = [&](std::string_view name) -> std::optional<BaseOffset> {
    const BaseOffset *entry = offsets.find(id(name));
    return entry ? std::optional{*entry} : std::nullopt;
  };

  const TmpID slot = id("slot"), rec = id("rec");
  const auto sym = module.names.find("sym");
  CHECK(find("slot") == BaseOffset{slot, 0});
  CHECK(find("p") == BaseOffset{slot, 2});
  CHECK(find("q") == BaseOffset{slot, 6});
  CHECK(find("g") == BaseOffset{sym, 8});
  CHECK(find("h") == BaseOffset{sym, 5});
  CHECK(find("k") == BaseOffset{{}, 10});
  CHECK(find("r") == BaseOffset{slot, 12});
  // 10 + 32767 exceeds the largest i16.
  CHECK(find("w") == BaseOffset{{}, -32759});
  CHECK(find("rec") == BaseOffset{rec, 0});
  CHECK(find("field") == BaseOffset{rec, 2});
  CHECK(find("made") == BaseOffset{id("made"), 0});
  // %n is a Normal parameter, %t has two definitions, %u reads %t, %v adds two addresses, and %next and %back are
  // offsets from %n, so none has an entry.
  for (const std::string_view name : {"n", "t", "u", "v", "next", "back"}) CHECK(!find(name));

  const auto resolve = [&](std::string_view name) { return offsets.resolve(Ref::tmp(id(name))); };
  CHECK(resolve("p") == BaseOffset{slot, 2});
  CHECK(resolve("n") == BaseOffset{id("n"), 0});
  CHECK(resolve("next") == BaseOffset{id("n"), 4});
  CHECK(resolve("back") == BaseOffset{id("n"), -2});
  CHECK(resolve("v") == BaseOffset{id("v"), 0});
  CHECK(offsets.resolve(zero_con) == BaseOffset{{}, 0});
  CHECK(!offsets.resolve(undef));
}
