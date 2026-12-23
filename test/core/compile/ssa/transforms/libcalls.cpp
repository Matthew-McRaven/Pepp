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

#include "core/compile/ir_ssa/transforms/libcalls.hpp"
#include <catch/catch.hpp>
#include <string>
#include <utility>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL libcall expansion", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  Function &fn = parse_function(R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %mul4 = mul %a, 4 : (i16, i16) -> i16
  %mul = mul 3, %a : (i16, i16) -> i16
  %div = div %a, %b : (i16, i16) -> i16
  %udiv = udiv %a, %b : (i16, i16) -> i16
  %rem = rem %a, %b : (i16, i16) -> i16
  %urem = urem %a, %b : (i16, i16) -> i16
  %wide = mul 5, 7 : (i32, i32) -> i32
  %shl = shl %a, %b : (i16, i16) -> i16
  %sar = sar %a, %b : (i16, i16) -> i16
  %shr = shr %a, %b : (i16, i16) -> i16
  %wideshl = shl %wide, %b : (i32, i16) -> i32
  %keep = shl %a, 3 : (i16, i16) -> i16
  %udiv8 = udiv %a, 8 : (i16, i16) -> i16
  %urem8 = urem %a, 8 : (i16, i16) -> i16
  %rem8 = rem %a, 8 : (i16, i16) -> i16
  %udivmin = udiv %a, -32768 : (i16, i16) -> i16
  ret %mul4
}
)",
                                module, sources);
  PassContext context(sources);
  context.start_pass(pepp::tc::Pass::ExpandLibcalls);
  expand_libcalls(module, &context);
  CHECK(verify(fn, module).empty());
  const auto record = record_pass(context, pepp::tc::Pass::ExpandLibcalls, module);
  CHECK(counter_value(record, LibcallCounter::StrengthReductions) == 4);
  CHECK(to_string(fn, module, sources) == R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %mul4 = shl %a, 2 : (i16, i16) -> i16
  %mul = call @__mulhi3(3, %a) : (i16, i16) -> i16
  %div = call @__divhi3(%a, %b) : (i16, i16) -> i16
  %udiv = call @__udivhi3(%a, %b) : (i16, i16) -> i16
  %rem = call @__modhi3(%a, %b) : (i16, i16) -> i16
  %urem = call @__umodhi3(%a, %b) : (i16, i16) -> i16
  %wide = call @__mulsi3(5, 7) : (i32, i32) -> i32
  %shl = call @__ashlhi3(%a, %b) : (i16, i16) -> i16
  %sar = call @__ashrhi3(%a, %b) : (i16, i16) -> i16
  %shr = call @__lshrhi3(%a, %b) : (i16, i16) -> i16
  %wideshl = call @__ashlsi3(%wide, %b) : (i32, i16) -> i32
  %keep = shl %a, 3 : (i16, i16) -> i16
  %udiv8 = shr %a, 3 : (i16, i16) -> i16
  %urem8 = and %a, 7 : (i16, i16) -> i16
  %rem8 = call @__modhi3(%a, 8) : (i16, i16) -> i16
  %udivmin = shr %a, 15 : (i16, i16) -> i16
  ret %mul4
}
)");

  // Each function is declared once, and expanding again declares nothing more.
  CHECK(module.declarations.size() == 10);
  expand_libcalls(module);
  CHECK(module.declarations.size() == 10);
}
