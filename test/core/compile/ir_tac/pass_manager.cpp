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
#include "core/compile/ir_tac/pass_manager.hpp"
#include <array>
#include <catch/catch.hpp>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "parse_function.hpp"

TEST_CASE("IL pass pipeline records each run in order", "[scope:core][scope:core.compile][kind:int][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_function(R"(define @f(%arg: i16) -> i16 {
^start:
  %product = mul %arg, 3 : (i16, i16) -> i16
  jump ^end

^end:
  ret %product
}
)",
                 module, sources);
  module.form = TACForm::SSA;

  constexpr std::array passes{Pass::SimplifyCFG, Pass::ExpandLibcalls};
  pepp::tc::remarks::PassLog log;
  PassContext context(sources);
  run_passes(module, passes, log, context, {.verify_each = true});
  REQUIRE(log.runs.size() == 3);
  CHECK(log.runs[0].pass == Pass::Input);
  CHECK(log.runs[1].pass == passes[0]);
  CHECK(log.runs[2].pass == passes[1]);
  CHECK_FALSE(log.runs[0].duration.has_value());
  CHECK(log.runs[1].duration.has_value());
  CHECK(log.runs[2].duration.has_value());
  CHECK_FALSE(log.runs[0].functions.at(0).changed);
  CHECK(log.runs[1].functions.at(0).changed);
  CHECK(log.runs[0].counters.at(std::to_underlying(TACCounter::Blocks)) == 2);
  CHECK(log.runs[1].counters.at(std::to_underlying(TACCounter::Blocks)) == 1);
  CHECK(log.runs[1].counters.at(std::to_underlying(TACCounter::RuntimeCalls)) == 0);
  CHECK(log.runs[2].counters.at(std::to_underlying(TACCounter::RuntimeCalls)) == 1);

  constexpr std::array continuation{Pass::Promote, Pass::GlobalValueNumbering, Pass::GlobalCodeMotion};
  CHECK(check_pass_pipeline(continuation, module.form) ==
        std::vector{TACForm::SSA, TACForm::NonStrictSSA, TACForm::SSA});
}

TEST_CASE("IL pass manager checks the full pipeline before recording runs",
          "[scope:core][scope:core.compile][kind:int][arch:*][!throws]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::remarks::PassLog log;
  pepp::tc::support::SourceFileTable sources;
  PassContext context(sources);

  constexpr std::array unschedulable{Pass::BuildSSA, Pass::Input};
  CHECK_THROWS_WITH(run_passes(module, unschedulable, log, context), "run 2 (input): cannot schedule this pass");
  CHECK(log.runs.empty());

  constexpr std::array rebuild{Pass::BuildSSA};
  CHECK_THROWS_WITH(check_pass_pipeline(rebuild, TACForm::NonStrictSSA),
                    "run 1 (ssa): expected non_ssa or ssa, got non_strict_ssa");

  // The first pass accepts and preserves out-of-SSA form, so only the second rejects it.
  constexpr std::array on_out_of_ssa{Pass::SimplifyJumps, Pass::ExpandLibcalls};
  CHECK_THROWS_WITH(check_pass_pipeline(on_out_of_ssa, TACForm::OutOfSSA),
                    "run 2 (expand_libcalls): expected non_ssa or ssa, got out_of_ssa");

  // Start after Pass::Input, which a pipeline cannot run.
  for (auto pass = std::to_underlying(Pass::Input) + 1; pass < std::to_underlying(Pass::Count); ++pass) {
    const std::array passes{static_cast<Pass>(pass)};
    CAPTURE(to_string(passes[0]));
    CHECK_THROWS_WITH(check_pass_pipeline(passes, TACForm::MachineSSA), Catch::Matchers::EndsWith(", got machine_ssa"));
    CHECK_THROWS_WITH(check_pass_pipeline(passes, TACForm::NoVRegs), Catch::Matchers::EndsWith(", got no_vregs"));
  }
}

TEST_CASE("IL pass pipeline accepts undef from Promote and ends in out-of-SSA form",
          "[scope:core][scope:core.compile][kind:int][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_function(R"(define @f(%n: i32) -> i32 {
^start:
  %slot = alloc 4 {align = 2} : (i16) -> i16
  %late = alloc 4 {align = 2} : (i16) -> i16
  store %n, %slot : (i32, i16) -> ()
  jump ^loop(0)

^loop(%i: i32):
  %old = load %late : (i16) -> i32
  store %i, %late : (i32, i16) -> ()
  %x = load %slot : (i16) -> i32
  %y = mul %x, 3 : (i32, i32) -> i32
  store %y, %slot : (i32, i16) -> ()
  %j = add %i, 1 : (i32, i32) -> i32
  %more = cmp.slt %j, 10 : (i32, i32) -> i32
  brif %more, ^loop(%j), ^done

^done:
  %r = load %slot : (i16) -> i32
  ret %r
}
)", module, sources);
  module.form = TACForm::SSA;

  constexpr std::array passes{Pass::Promote,     Pass::ExpandLibcalls, Pass::LowerSwitches,
                              Pass::DestructSSA, Pass::SimplifyJumps,  Pass::PlaceBlocks};
  pepp::tc::remarks::PassLog log;
  PassContext context(sources);
  // ^loop loads %late before the first store, so Promote adds undef, which verify_each must accept.
  CHECK_NOTHROW(run_passes(module, passes, log, context, {.verify_each = true}));
  CHECK(module.form == TACForm::OutOfSSA);
}
