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
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "core/compile/ir_ssa/pass_contracts.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/langs/c/data_layout.hpp"

TEST_CASE("SSA optimization, legalization and codegen preparation passes",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  namespace c = pepp::tc::c;

  const pepp::tc::observe::PassLog log;
  // cc runs a level's optimizations, then the target's legalization and, for assembly, codegen preparation. A pass
  // limit of 0 runs only the legalization and the codegen preparation.
  for (const auto &target : {c::pep10(), c::rv32()}) {
    auto required = legalization_passes(target);
    const auto prepare = codegen_prepare_passes(target);
    required.insert(required.end(), prepare.begin(), prepare.end());
    CHECK_NOTHROW(check_pass_pipeline(required, log));
    for (const auto level : {OptimizationLevel::O0, OptimizationLevel::O1, OptimizationLevel::O2}) {
      auto passes = optimization_passes(level);
      passes.insert(passes.end(), required.begin(), required.end());
      CHECK_NOTHROW(check_pass_pipeline(passes, log));
    }
  }
  CHECK(optimization_passes(OptimizationLevel::O0) == std::vector{Pass::BuildSSA});
  CHECK(legalization_passes(c::pep10()) == std::vector{Pass::StrengthReduction, Pass::ExpandLibcalls});
  CHECK(codegen_prepare_passes(c::pep10()) ==
        std::vector{Pass::BuildTAC, Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks});
}
