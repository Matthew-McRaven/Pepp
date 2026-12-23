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

#include "core/compile/ir_ssa/analysis/alias.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/analysis/global_alias.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

namespace {
using namespace pepp::tc::ssa;

// The analyses of one function parsed from IL text.
struct Analyzed {
  Module module;
  pepp::tc::support::SourceFileTable sources;
  const Function &fn;
  std::vector<std::string> names;
  BaseOffsets offsets;
  GlobalAliasAnalysis globals;
  AliasAnalysis alias;

  explicit Analyzed(std::string_view text)
      : fn(parse_function(text, module, sources)), names(tmp_names(fn, module)),
        offsets(fn, ControlFlowGraph(fn), UseDefLists(fn)), globals(module),
        alias(fn, offsets, module.layout, &globals) {
    CHECK(verify(fn, module).empty());
    CHECK(verify_ssa(fn, module).empty());
  }
  BaseOffset resolve_tmp(std::string_view name) const {
    const auto found = std::ranges::find(names, name);
    REQUIRE(found != names.end());
    return *offsets.resolve(Ref::tmp(TmpID{static_cast<u32>(found - names.begin())}));
  }
};
} // namespace

TEST_CASE("IL alias escapes", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // Each local's name says how the code uses it. %defined_later escapes through %late. ^earlier reads %late, and the
  // text defines it later, in ^later.
  const Analyzed uses(R"(!pair = { i16, i16 }
define @f(%n: i16, %kept.byval: i16 {byval = !pair}, ...) -> i16 {
^start:
  %kept.accessed = alloc 4 {align = 2} : (i16) -> i16
  %kept.blit_source = alloc 4 {align = 2} : (i16) -> i16
  %kept.blit_destination = alloc 4 {align = 2} : (i16) -> i16
  %kept.struct_argument = alloc 4 {align = 2} : (i16) -> i16
  %stored = alloc 4 {align = 2} : (i16) -> i16
  %argument = alloc 2 {align = 2} : (i16) -> i16
  %callee = alloc 2 {align = 2} : (i16) -> i16
  %block_argument = alloc 2 {align = 2} : (i16) -> i16
  %tested = alloc 2 {align = 2} : (i16) -> i16
  %returned = alloc 2 {align = 2} : (i16) -> i16
  %compared = alloc 2 {align = 2} : (i16) -> i16
  %indexed = alloc 4 {align = 2} : (i16) -> i16
  %listed = alloc 2 {align = 2} : (i16) -> i16
  %started = alloc 2 {align = 2} : (i16) -> i16
  %defined_later = alloc 4 {align = 2} : (i16) -> i16
  %field = add %kept.accessed, 2 : (i16, i16) -> i16
  store 1, %field : (i16, i16) -> ()
  %v = load %field : (i16) -> i16
  %w = load %kept.byval : (i16) -> i16
  blit %kept.blit_source, %kept.blit_destination {size = 4} : (i16, i16) -> ()
  call @g(%kept.struct_argument) : (i16 {byval = !pair}) -> ()
  %offset = add %stored, 2 : (i16, i16) -> i16
  store %offset, @sym : (i16, i16) -> ()
  %result = call @g(%argument) : (i16) -> !pair
  call %callee() : () -> ()
  %c = cmp.eq %compared, 0 : (i16, i16) -> i16
  %e = add %indexed, %n : (i16, i16) -> i16
  %a = vaarg %listed : (i16) -> i16
  vastart %started : (i16) -> ()
  jump ^later

^earlier:
  store %late, @sym : (i16, i16) -> ()
  brif %tested, ^next(%block_argument), ^next(0)

^later:
  %late = add %defined_later, 2 : (i16, i16) -> i16
  jump ^earlier

^next(%p: i16):
  ret %returned
}
)");
  for (const std::string_view name :
       {"kept.byval", "kept.accessed", "kept.blit_source", "kept.blit_destination", "kept.struct_argument"}) {
    CAPTURE(name);
    CHECK(!uses.alias.escapes(uses.resolve_tmp(name)));
  }
  // %n is not a local, so a call may access the memory at the address in %n.
  for (const std::string_view name : {"n", "stored", "argument", "callee", "block_argument", "tested", "returned",
                                      "compared", "indexed", "listed", "started", "defined_later"}) {
    CAPTURE(name);
    CHECK(uses.alias.escapes(uses.resolve_tmp(name)));
  }

  const Analyzed returned_aggregate(R"(!pair = { i16, i16 }
define @f() -> !pair {
^start:
  %slot = alloc 4 {align = 2} : (i16) -> i16
  ret %slot
}
)");
  CHECK(!returned_aggregate.alias.escapes(returned_aggregate.resolve_tmp("slot")));
}

TEST_CASE("IL alias of two locations", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum Aliasing;
  const Analyzed f(R"(@private = internal global <{i16 0}>
@leaked = internal global <{i16 0}>
@listed = internal global <{i16 0}>
@table = global <{i16 @listed}>
define @f(%p: i16, %q: i16) -> i16 {
^start:
  %a = alloc 8 {align = 2} : (i16) -> i16
  %b = alloc 8 {align = 2} : (i16) -> i16
  %escaped = alloc 8 {align = 2} : (i16) -> i16
  %a2 = add %a, 2 : (i16, i16) -> i16
  %far = add %a, -32768 : (i16, i16) -> i16
  %p2 = add %p, 2 : (i16, i16) -> i16
  %high = add %p, 32767 : (i16, i16) -> i16
  %low = add %p, -32768 : (i16, i16) -> i16
  %x = copy @x : (i16) -> i16
  %x2 = add %x, 2 : (i16, i16) -> i16
  %y = copy @y : (i16) -> i16
  %four = copy 4 : (i16) -> i16
  %private = copy @private : (i16) -> i16
  %leaked = copy @leaked : (i16) -> i16
  %listed = copy @listed : (i16) -> i16
  store %escaped, %x : (i16, i16) -> ()
  store %leaked, %x : (i16, i16) -> ()
  ret 0
}
)");

  // Each expected result is worked out by hand.
  struct OneBase {
    std::string_view first;
    u64 first_size;
    std::string_view second;
    u64 second_size;
    AliasResult expected;
  };
  const OneBase one_base[] = {
      {"a", 2, "a2", 2, {NoAlias}},
      {"a2", 2, "a", 4, {MustAlias, 2}},
      {"a", 4, "a2", 2, {MustAlias, -2}},
      {"p", 2, "p2", 2, {NoAlias}},
      {"p", 4, "p2", 2, {MustAlias, -2}},
      {"x2", 2, "x", 4, {MustAlias, 2}},
      // In i16, %low is one byte past %high.
      {"high", 2, "low", 2, {MustAlias, -1}},
      // %far is 32768 bytes past %a, inside a location longer than the largest i16 offset.
      {"far", 2, "a", 40000, {MustAlias, 32768}},
  };
  for (const auto &[first, first_size, second, second_size, expected] : one_base) {
    CAPTURE(first, first_size, second, second_size);
    CHECK(f.alias.alias({f.resolve_tmp(first), first_size}, {f.resolve_tmp(second), second_size}) == expected);
  }
  // -4 and 65532 are one address in i16.
  CHECK(f.alias.alias({{{}, -4}, 2}, {{{}, 65532}, 2}) == AliasResult{MustAlias, 0});

  struct TwoBases {
    std::string_view first, second;
    Aliasing expected;
  };
  const TwoBases two_bases[] = {
      // Even an escaped local never aliases another local, a symbol or a constant address.
      {"a", "b", NoAlias},
      {"escaped", "a", NoAlias},
      {"escaped", "x", NoAlias},
      {"escaped", "four", NoAlias},
      // An unknown base may alias anything but a local or internal data whose address does not escape.
      {"p", "a", NoAlias},
      {"p", "escaped", MayAlias},
      {"p", "q", MayAlias},
      {"p", "x", MayAlias},
      {"p", "four", MayAlias},
      // Two external symbols, or an external symbol and a constant address, may coincide.
      {"x", "y", MayAlias},
      {"x", "four", MayAlias},
      // Internal data never aliases another symbol.
      {"private", "x", NoAlias},
      {"leaked", "private", NoAlias},
      {"leaked", "x", NoAlias},
      // Internal data whose address never escapes aliases no unknown base and no constant address.
      {"private", "p", NoAlias},
      {"private", "four", NoAlias},
      {"leaked", "p", MayAlias},
      {"leaked", "four", MayAlias},
      // @table's initializer lets the address of @listed escape.
      {"listed", "p", MayAlias},
  };
  for (const auto &[first, second, expected] : two_bases) {
    CAPTURE(first, second);
    CHECK(f.alias.alias({f.resolve_tmp(first), 2}, {f.resolve_tmp(second), 2}) == AliasResult{expected});
    CHECK(f.alias.alias({f.resolve_tmp(second), 2}, {f.resolve_tmp(first), 2}) == AliasResult{expected});
  }
}
