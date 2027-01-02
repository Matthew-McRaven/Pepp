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

#include "core/compile/ir_tac/transforms/simplify_cfg.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"

TEST_CASE("IL CFG simplification", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;

  const auto record = run_case_function("simplify_cfg", "g");
  CHECK(counter_value(record, SimplifyCFGCounter::BlockParamsRemoved) == 1);
  CHECK(counter_value(record, SimplifyCFGCounter::BlocksMerged) == 3);
}
