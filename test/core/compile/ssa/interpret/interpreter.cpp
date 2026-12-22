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

#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include <catch/catch.hpp>
#include "core/langs/ssa/parser.hpp"

TEST_CASE("IL interpreter", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diagnostics;
  // @fact calls itself through a pointer stored in @table.
  parse(diagnostics, module, sources, R"(target pep10
@table = constant <{ i16 @fact }>

define @fact(%n: i16) -> i16 {
^start:
  %small = cmp.sle %n, 1 : (i16, i16) -> i16
  brif %small, ^one, ^recurse

^one:
  ret 1

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %f = load @table : (i16) -> i16
  %r = call %f(%m) : (i16) -> i16
  %p = mul %n, %r : (i16, i16) -> i16
  ret %p
}

define @main() -> i16 {
^start:
  %r = call @fact(5) : (i16) -> i16
  ret %r
}

define @spin() {
^start:
  jump ^loop

^loop:
  jump ^loop
}

define @null() -> i16 {
^start:
  %v = load 0 : (i16) -> i16
  ret %v
}
)");
  REQUIRE(diagnostics.count() == 0);

  const auto factorial = run(module, "main");
  REQUIRE(factorial);
  CHECK(*factorial == std::optional<i64>{120});
  const auto spin = run(module, "spin", RunLimits{.steps = 100});
  REQUIRE_FALSE(spin);
  CHECK(spin.error().code == RunErrorCode::StepLimit);
  const auto null = run(module, "null");
  REQUIRE_FALSE(null);
  CHECK(to_string(null.error(), module) == "@null ^start: an access outside the program's memory");
  const auto parameters = run(module, "fact");
  REQUIRE_FALSE(parameters);
  CHECK(parameters.error().code == RunErrorCode::EntryHasParameters);
  const auto missing = run(module, "missing");
  REQUIRE_FALSE(missing);
  CHECK(to_string(missing.error(), module) == "no function @missing");
}
