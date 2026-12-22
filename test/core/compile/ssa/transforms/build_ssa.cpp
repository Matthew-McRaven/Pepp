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

#include "core/compile/ir_ssa/transforms/build_ssa.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL SSA construction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Parses one function, runs build_ssa() on it, and returns its printed text. Also stores the function's counters in
  // the caller's record, if any.
  const auto rewrite = [](std::string_view text, pepp::tc::observe::FunctionRecord *record = nullptr) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    PassContext context(sources);
    context.start_pass(pepp::tc::Pass::BuildSSA);
    CHECK(build_ssa(fn, module, &context).empty());
    CHECK(verify(fn, module).empty());
    CHECK(verify_ssa(fn, module).empty());
    if (record) *record = record_pass(context, pepp::tc::Pass::BuildSSA, module);
    return to_string(fn, module, sources);
  };

  // Both ^start and ^loop assign %x and %s, so ^loop takes each as a parameter.
  CHECK(rewrite(R"(define @f() -> i32 {
^start:
  %x = copy 100 : (i32) -> i32
  %s = copy 0 : (i32) -> i32
  jump ^loop

^loop:
  %s = add %s, %x : (i32, i32) -> i32
  %x = sub %x, 1 : (i32, i32) -> i32
  brif %x, ^loop, ^end

^end:
  ret %s
}
)") == R"(define @f() -> i32 {
^start:
  %x = copy 100 : (i32) -> i32
  %s = copy 0 : (i32) -> i32
  jump ^loop(%x, %s)

^loop(%x.1: i32, %s.1: i32):
  %s.2 = add %s.1, %x.1 : (i32, i32) -> i32
  %x.2 = sub %x.1, 1 : (i32, i32) -> i32
  brif %x.2, ^loop(%x.2, %s.2), ^end

^end:
  ret %s.2
}
)");

  // Both definitions of %t are dead at the end of ^start, and ^join merges the two definitions of %z.
  pepp::tc::observe::FunctionRecord record;
  CHECK(rewrite(R"(define @g() -> i32 {
^start:
  %z = copy undef : (i32) -> i32
  %t = copy 1 : (i32) -> i32
  %t = add %t, %t : (i32, i32) -> i32
  call @h(%t) : (i32) -> ()
  brif %t, ^then, ^join

^then:
  %z = copy 2 : (i32) -> i32
  brif %z, ^join, ^join

^join:
  ret %z
}
)",
                &record) == R"(define @g() -> i32 {
^start:
  %z = copy undef : (i32) -> i32
  %t = copy 1 : (i32) -> i32
  %t.1 = add %t, %t : (i32, i32) -> i32
  call @h(%t.1) : (i32) -> ()
  brif %t.1, ^then, ^join(%z)

^then:
  %z.1 = copy 2 : (i32) -> i32
  brif %z.1, ^join(%z.1), ^join(%z.1)

^join(%z.2: i32):
  ret %z.2
}
)");
  CHECK(counter_value(record, BuildSSACounter::BlockParamsInserted) == 1);

  // %i enters ^loop as a parameter and is assigned again there, so ^loop lies in its own frontier.
  CHECK(rewrite(R"(define @h() -> i32 {
^start:
  jump ^loop(0)

^loop(%i: i32):
  %i = add %i, 1 : (i32, i32) -> i32
  brif %i, ^loop(%i), ^done

^done:
  ret %i
}
)") == R"(define @h() -> i32 {
^start:
  jump ^loop(0)

^loop(%i: i32):
  %i.1 = add %i, 1 : (i32, i32) -> i32
  brif %i.1, ^loop(%i.1), ^done

^done:
  ret %i.1
}
)");

  // ^start reads %y before defining it, and no definition of %x reaches ^end.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  Function &uninitialized = parse_function(R"(define @k(%c: i32) -> i32 {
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
                                           module, sources);
  std::vector<std::string> messages;
  for (const VerifierError &error : build_ssa(uninitialized, module))
    messages.push_back(to_string(error.code, error.argument));
  CHECK(messages == std::vector{to_string(VerifierErrorCode::Value_Uninitialized, "y"),
                                to_string(VerifierErrorCode::Value_Uninitialized, "x")});
}
