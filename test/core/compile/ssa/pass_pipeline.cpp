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

TEST_CASE("SSA default pipelines", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::ssa;
  namespace c = pepp::tc::c;

  const pepp::tc::observe::PassLog log;
  for (const auto &target : {c::pep10(), c::rv32()})
    for (const auto level : {OptimizationLevel::O0, OptimizationLevel::O1, OptimizationLevel::O2})
      CHECK_NOTHROW(check_pass_pipeline(default_pipeline(level, target), log));
  CHECK(default_pipeline(OptimizationLevel::O0, c::pep10()) ==
        std::vector{Pass::BuildSSA, Pass::ExpandLibcalls, Pass::ExpandWideIntegers});
}
