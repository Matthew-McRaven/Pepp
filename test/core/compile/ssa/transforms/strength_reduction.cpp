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

#include "core/compile/ir_ssa/transforms/strength_reduction.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"

TEST_CASE("IL strength reduction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  const auto record = run_pass(R"(define @f(%a: i16, %b: i32, %f: f32) -> i16 {
^start:
  %mul4 = mul %a, 4 : (i16, i16) -> i16
  %mul8 = mul 8, %a : (i16, i16) -> i16
  %wide = mul %b, 65536 : (i32, i32) -> i32
  %udiv8 = udiv %a, 8 : (i16, i16) -> i16
  %urem8 = urem %a, 8 : (i16, i16) -> i16
  %udivmin = udiv %a, -32768 : (i16, i16) -> i16
  %mul3 = mul %a, 3 : (i16, i16) -> i16
  %rem8 = rem %a, 8 : (i16, i16) -> i16
  %fmul = mul %f, 4 : (f32, f32) -> f32
  ret %mul4
}
)",
                               pepp::tc::Pass::StrengthReduction, {});
  CHECK(counter_value(record, StrengthReductionCounter::StrengthReductions) == 6);
  CHECK(*record.text == R"(define @f(%a: i16, %b: i32, %f: f32) -> i16 {
^start:
  %mul4 = shl %a, 2 : (i16, i16) -> i16
  %mul8 = shl %a, 3 : (i16, i16) -> i16
  %wide = shl %b, 16 : (i32, i16) -> i32
  %udiv8 = shr %a, 3 : (i16, i16) -> i16
  %urem8 = and %a, 7 : (i16, i16) -> i16
  %udivmin = shr %a, 15 : (i16, i16) -> i16
  %mul3 = mul %a, 3 : (i16, i16) -> i16
  %rem8 = rem %a, 8 : (i16, i16) -> i16
  %fmul = mul %f, 4 : (f32, f32) -> f32
  ret %mul4
}
)");
}
