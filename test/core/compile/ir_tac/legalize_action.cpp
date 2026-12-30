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
#include "core/compile/ir_tac/legalize_action.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/target/subtarget.hpp"
#include "parse_function.hpp"

using namespace pepp::tc;
using namespace pepp::tc::tac;

namespace {
std::vector<LegalizeAction> actions(const Subtarget &subtarget, const Function &fn) {
  std::vector<LegalizeAction> ret;
  for (const auto &ins : fn.blocks[0]->ins) ret.push_back(operation_action(subtarget, fn, ins));
  return ret;
}
} // namespace

TEST_CASE("IL operation actions", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum LegalizeAction;
  using enum riscv::Extensions;
  using namespace bits;

  {
    Module module;
    support::SourceFileTable sources;
    const auto &fn = parse_function(R"(define @f(%a: i16, %x: f32) -> i16 {
^start:
  %constant = shl %a, 3 : (i16, i16) -> i16
  %variable = shl %a, %a : (i16, i16) -> i16
  %div = div %a, %a : (i16, i16) -> i16
  %add = add %a, %a : (i16, i16) -> i16
  %float = mul %x, %x : (f32, f32) -> f32
  ret %add
}
)",
                                    module, sources);
    CHECK(actions(module.subtarget, fn) == std::vector{Legal, LibCall, LibCall, Legal, Legal});
  }

  Module module;
  support::SourceFileTable sources;
  const auto &fn = parse_function(R"(target rv32
define @f(%a: i32, %b: i64) -> i32 {
^start:
  %mul = mul %a, %a : (i32, i32) -> i32
  %wide_mul = mul %b, %b : (i64, i64) -> i64
  %div = div %a, %a : (i32, i32) -> i32
  %wide_div = div %b, %b : (i64, i64) -> i64
  %shift = shl %a, %a : (i32, i32) -> i32
  %constant = shl %b, 3 : (i64, i32) -> i64
  %variable = shl %b, %a : (i64, i32) -> i64
  %cmp = cmp.slt %b, %b : (i64, i64) -> i32
  ret %a
}
)",
                                  module, sources);
  CHECK(actions(module.subtarget, fn) ==
        std::vector{LibCall, LibCall, LibCall, LibCall, Legal, Expand, LibCall, Expand});
  module.subtarget.extensions = I | Zmmul;
  CHECK(actions(module.subtarget, fn) == std::vector{Legal, Expand, LibCall, LibCall, Legal, Expand, LibCall, Expand});
  module.subtarget.extensions = I | M | Zmmul;
  CHECK(actions(module.subtarget, fn) == std::vector{Legal, Expand, Legal, LibCall, Legal, Expand, LibCall, Expand});
}
