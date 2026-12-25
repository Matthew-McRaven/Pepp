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
#include <iterator>
#include <vector>
#include "core/compile/ir_ssa/il_form.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/target/data_layout.hpp"

TEST_CASE("SSA optimization, legalization and codegen preparation passes",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;

  // Mirrors how cc builds its pass list under --pass-limit.
  for (const auto &target : {pep10(), rv32()})
    for (const auto level : {OptimizationLevel::O0, OptimizationLevel::O1, OptimizationLevel::O2}) {
      auto required = legalization_passes(target);
      const auto prepare = codegen_prepare_passes(level, target);
      required.insert(required.end(), prepare.begin(), prepare.end());
      const auto optimizations = optimization_passes(level);
      for (std::ptrdiff_t limit = 0; limit <= std::ssize(optimizations); ++limit) {
        std::vector passes(optimizations.begin(), optimizations.begin() + limit);
        const auto forms = check_pass_pipeline(passes);
        const auto repair = ssa_repair_passes(forms.empty() ? IlForm::General : forms.back());
        passes.insert(passes.end(), repair.begin(), repair.end());
        passes.insert(passes.end(), required.begin(), required.end());
        CAPTURE(level, limit);
        CHECK_NOTHROW(check_pass_pipeline(passes));
      }
    }
  CHECK(optimization_passes(OptimizationLevel::O0) == std::vector{Pass::BuildSSA});
  CHECK(legalization_passes(pep10()) == std::vector{Pass::StrengthReduction, Pass::ExpandLibcalls});
  CHECK(codegen_prepare_passes(OptimizationLevel::O0, pep10()) ==
        std::vector{Pass::BuildTAC, Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks});
  CHECK(codegen_prepare_passes(OptimizationLevel::O1, pep10()).front() == Pass::SinkAddresses);
}
