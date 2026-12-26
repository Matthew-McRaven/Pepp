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
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/target/data_layout.hpp"

TEST_CASE("SSA optimization, legalization and codegen preparation passes",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;

  for (const auto &target : {pep10(), rv32()})
    for (const auto level : {OptimizationLevel::O0, OptimizationLevel::O1, OptimizationLevel::O2})
      for (u32 limit = 0; limit <= optimization_passes(level).size(); ++limit) {
        CAPTURE(level, limit);
        CHECK_NOTHROW(check_pass_pipeline(default_passes(level, target, limit)));
      }
  CHECK(optimization_passes(OptimizationLevel::O0) == std::vector{Pass::BuildSSA});
  CHECK(legalization_passes(pep10()) == std::vector{Pass::StrengthReduction, Pass::ExpandLibcalls});
  CHECK(codegen_prepare_passes(OptimizationLevel::O0, pep10()) ==
        std::vector{Pass::BuildTAC, Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks});
  CHECK(codegen_prepare_passes(OptimizationLevel::O1, pep10()).front() == Pass::SinkAddresses);
  CHECK(build_module_optimization_pipeline(OptimizationLevel::O0, std::nullopt).empty());
  CHECK(build_codegen_pipeline(OptimizationLevel::O1, pep10(), 0).front() == Pass::BuildSSA);
}
