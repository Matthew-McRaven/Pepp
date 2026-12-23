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
#include "core/compile/ir_ssa/analysis/call_graph.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <stdexcept>
#include <string_view>
#include <vector>
#include "core/langs/ssa/parser.hpp"

TEST_CASE("IL call graph", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diag;
  parse(diag, module, sources, R"(declare @ext(i16)
@table = global <{i16 @listed}>

define @main() -> i16 {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  store @stored, %slot : (i16, i16) -> ()
  %pointer = load %slot : (i16) -> i16
  call %pointer() : () -> ()
  call @ext(@passed) : (i16) -> ()
  call @shifted+2() : () -> ()
  %a = call @even(2) : (i16) -> i16
  %b = call @self(%a) : (i16) -> i16
  %c = call @leaf(%b) : (i16) -> i16
  jump ^done(@joined)

^done(%d: i16):
  ret %c
}

define @even(%n: i16) -> i16 {
^start:
  %m = call @odd(%n) : (i16) -> i16
  ret %m
}

define @odd(%n: i16) -> i16 {
^start:
  %m = call @even(%n) : (i16) -> i16
  ret %m
}

define @self(%n: i16) -> i16 {
^start:
  %m = call @self(%n) : (i16) -> i16
  ret %m
}

define @leaf(%n: i16) -> i16 {
^start:
  ret @returned
}

define @stored() { ^start: ret }
define @listed() { ^start: ret }
define @passed() { ^start: ret }
define @returned() { ^start: ret }
define @joined() { ^start: ret }
define @shifted() { ^start: ret }
)");
  REQUIRE(diag.count() == 0);
  const CallGraph graph(module);

  std::vector<std::vector<std::string_view>> components;
  for (u32 i = 0; i < graph.component_count(); ++i) {
    auto &names = components.emplace_back();
    for (const Function *fn : graph.component(i)) names.push_back(module.names.text(fn->name));
    std::ranges::sort(names);
  }
  // Callees precede their callers.
  CHECK(components == std::vector<std::vector<std::string_view>>{{"even", "odd"},
                                                                 {"self"},
                                                                 {"leaf"},
                                                                 {"main"},
                                                                 {"stored"},
                                                                 {"listed"},
                                                                 {"passed"},
                                                                 {"returned"},
                                                                 {"joined"},
                                                                 {"shifted"}});

  struct Expected {
    std::string_view name;
    bool recursive = false;
    bool address_taken = false;
    u32 direct_calls = 0;
  };
  const std::array<Expected, 11> expected{{{.name = "main"},
                                           {.name = "even", .recursive = true, .direct_calls = 2},
                                           {.name = "odd", .recursive = true, .direct_calls = 1},
                                           {.name = "self", .recursive = true, .direct_calls = 2},
                                           {.name = "leaf", .direct_calls = 1},
                                           {.name = "stored", .address_taken = true},
                                           {.name = "listed", .address_taken = true},
                                           {.name = "passed", .address_taken = true},
                                           {.name = "returned", .address_taken = true},
                                           {.name = "joined", .address_taken = true},
                                           {.name = "shifted", .address_taken = true}}};
  REQUIRE(module.functions.size() == expected.size());
  for (u32 i = 0; i < expected.size(); ++i) {
    const Function &fn = *module.functions[i];
    INFO(expected[i].name);
    CHECK(module.names.text(fn.name) == expected[i].name);
    CHECK(graph.is_recursive(fn) == expected[i].recursive);
    CHECK(graph.has_address_taken(fn) == expected[i].address_taken);
    CHECK(graph.direct_call_count(fn) == expected[i].direct_calls);
  }
  // The calls of %pointer, @ext and @shifted+2 have no direct callee in the Module.
  const Function &caller = *module.functions[0];
  const std::vector<Ins> &ins = caller.start()->ins;
  CHECK(graph.direct_callee(caller, ins[6]) == module.functions[1].get());
  for (const u32 i : {3u, 4u, 5u}) CHECK(graph.direct_callee(caller, ins[i]) == nullptr);
  // A default Function has no name in the Module.
  Function outsider;
  CHECK_THROWS_AS(graph.is_recursive(outsider), std::out_of_range);
}
