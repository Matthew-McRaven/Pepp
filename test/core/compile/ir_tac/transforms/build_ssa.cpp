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

#include "core/compile/ir_tac/transforms/build_ssa.hpp"
#include <catch/catch.hpp>
#include <stdexcept>
#include "../run_pass.hpp"

TEST_CASE("IL SSA construction", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::tac;

  CHECK(counter_value(run_case_function("build_ssa", "g"), BuildSSACounter::BlockParamsInserted) == 1);

  // Both %y and %x may be uninitialized, and the error names only %y.
  CHECK_THROWS_MATCHES(run_pass(R"(define @k(%c: i32) -> i32 {
^start:
  %y = add %y, 1 : (i32, i32) -> i32
  brif %c, ^then, ^end

^then:
  %x = copy %y : (i32) -> i32
  ret %x

^end:
  ret %x
}
)",
                                pepp::tc::Pass::BuildSSA, TACForm::NonSSA),
                       std::runtime_error, Catch::Matchers::Message("@k: Temporary %y may be used uninitialized"));
}
