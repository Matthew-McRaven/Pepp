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
#include "core/compile/ir_ssa/pass_manager.hpp"
#include <array>
#include <catch/catch.hpp>
#include <utility>
#include <vector>
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_contracts.hpp"
#include "parse_function.hpp"

TEST_CASE("SSA pass pipeline records each run in order", "[scope:core][scope:core.compile][kind:int][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_function(R"(define @f(%arg: i16) -> i16 {
^start:
  %product = mul %arg, 3 : (i16, i16) -> i16
  ret %product

^dead:
  ret 0
}
)", module, sources);

  constexpr std::array passes{Pass::RemoveUnreachableBlocks, Pass::ExpandLibcalls};
  pepp::tc::observe::PassLog log;
  PassContext context(sources);
  run_passes(module, passes, log, context);
  REQUIRE(log.runs.size() == 3);
  CHECK(log.runs[0].pass == Pass::Input);
  CHECK(log.runs[1].pass == passes[0]);
  CHECK(log.runs[2].pass == passes[1]);
  CHECK_FALSE(log.runs[0].duration.has_value());
  CHECK(log.runs[1].duration.has_value());
  CHECK(log.runs[2].duration.has_value());
  CHECK(log.runs[0].counters.at(std::to_underlying(IlCounter::Blocks)) == 2);
  CHECK(log.runs[1].counters.at(std::to_underlying(IlCounter::Blocks)) == 1);
  CHECK(log.runs[1].counters.at(std::to_underlying(IlCounter::RuntimeCalls)) == 0);
  CHECK(log.runs[2].counters.at(std::to_underlying(IlCounter::RuntimeCalls)) == 1);

  constexpr std::array continuation{Pass::ExpandWideIntegers, Pass::BuildSSA, Pass::RemoveUnreachableBlocks,
                                    Pass::Promote, Pass::BuildSSA};
  CHECK(check_pass_pipeline(continuation, log) ==
        std::vector{IlForm::General, IlForm::SSA, IlForm::SSA, IlForm::General, IlForm::SSA});
}

TEST_CASE("SSA checks the full pipeline before recording runs",
          "[scope:core][scope:core.compile][kind:int][arch:*][!throws]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::observe::PassLog log;
  pepp::tc::support::SourceFileTable sources;
  PassContext context(sources);

  constexpr std::array wrong_order{Pass::RemoveUnreachableBlocks, Pass::ExpandWideIntegers, Pass::ExpandLibcalls};
  CHECK_THROWS_WITH(run_passes(module, wrong_order, log, context),
                    "run 2 (expand_wide_integers): requires expand_libcalls to run first");
  CHECK(log.runs.empty());

  constexpr std::array unimplemented{Pass::BuildSSA, Pass::DeadCodeElimination};
  CHECK_THROWS_WITH(run_passes(module, unimplemented, log, context),
                    "run 2 (dead_code_elimination): pass is unimplemented");
  CHECK(log.runs.empty());

  constexpr std::array rebuild{Pass::BuildSSA};
  CHECK_THROWS_WITH(check_pass_pipeline(rebuild, log, IlForm::SSADominanceBroken),
                    "run 1 (ssa): expected general IL or SSA, got SSA requiring dominance repair");

  // The first pass accepts and preserves TAC, so only the second rejects it.
  constexpr std::array on_tac{Pass::RemoveUnreachableBlocks, Pass::ExpandLibcalls};
  CHECK_THROWS_WITH(check_pass_pipeline(on_tac, log, IlForm::TAC),
                    "run 2 (expand_libcalls): expected general IL or SSA, got TAC");
}

TEST_CASE("SSA passes do not modify preserved analyses", "[scope:core][scope:core.compile][kind:int][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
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

^dead:
  ret 0
}
)", module, sources);

  constexpr std::array passes{
      Pass::Promote,       Pass::BuildSSA,      Pass::ExpandLibcalls, Pass::ExpandWideIntegers,     Pass::BuildTAC,
      Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks,    Pass::RemoveUnreachableBlocks};
  pepp::tc::observe::PassLog log;
  PassContext context(sources);
  // ^loop loads %late before the first store, so Promote introduces undef. run_passes() rejects undef introduced by any
  // other pass.
  CHECK_NOTHROW(run_passes(module, passes, log, context, {.verify_analyses = true}));
}
