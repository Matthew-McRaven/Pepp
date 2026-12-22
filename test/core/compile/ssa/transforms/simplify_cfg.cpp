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

#include "core/compile/ir_ssa/transforms/simplify_cfg.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL CFG simplification", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Parses one function, runs simplify_cfg() on it, and returns its printed text. If given a record, stores the
  // function's counters in it.
  const auto rewrite = [](std::string_view text, pepp::tc::observe::FunctionRecord *record = nullptr) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    PassContext context(sources);
    context.start_pass(pepp::tc::Pass::SimplifyCFG);
    simplify_cfg(fn, &context);
    CHECK(verify(fn, module).empty());
    CHECK(verify_ssa(fn, module).empty());
    if (record) *record = record_pass(context, pepp::tc::Pass::SimplifyCFG, module);
    return to_string(fn, module, sources);
  };

  // Removing ^dead leaves ^next with one incoming edge. The add merged into ^start keeps its location, and the new copy
  // has none.
  CHECK(rewrite(R"(define @f(%x: i32) -> i32 {
^start:
  %y = add %x, 1 : (i32, i32) -> i32
  jump ^next(5)

^next(%p: i32):
  %z = add %y, %p {loc = ["f.c", 3, 5]} : (i32, i32) -> i32
  ret %z

^dead:
  jump ^next(7)
}
)") == R"(define @f(%x: i32) -> i32 {
^start:
  %y = add %x, 1 : (i32, i32) -> i32
  %p = copy 5 : (i32) -> i32
  %z = add %y, %p {loc = ["f.c", 3, 5]} : (i32, i32) -> i32
  ret %z
}
)");

  // The brif becomes the `jump ^join(%x)` shared by ^a and ^b, and the switch becomes the `ret %p` shared by ^zero and
  // ^one.
  pepp::tc::observe::FunctionRecord record;
  CHECK(rewrite(R"(define @g(%c: i32, %x: i32) -> i32 {
^start:
  brif %c, ^a, ^b

^a:
  jump ^join(%x)

^b:
  jump ^join(%x)

^join(%p: i32):
  switch %p, ^zero, [1: ^one]

^zero:
  ret %p

^one:
  ret %p
}
)",
                &record) == R"(define @g(%c: i32, %x: i32) -> i32 {
^start:
  %p = copy %x : (i32) -> i32
  ret %p
}
)");
  CHECK(counter_value(record, SimplifyCFGCounter::BlockParamsRemoved) == 1);
  CHECK(counter_value(record, SimplifyCFGCounter::BlocksMerged) == 1);
  CHECK(counter_value(record, SimplifyCFGCounter::JumpsReplaced) == 2);

  // ^join keeps its parameter, since ^start passes it different arguments. The equal arguments to ^end turn the brif in
  // ^join into a jump, and ^end merges into ^join.
  CHECK(rewrite(R"(define @h(%c: i32, %d: i32) -> i32 {
^start:
  brif %c, ^join(1), ^join(0)

^join(%p: i32):
  brif %d, ^end(%p), ^end(%p)

^end(%q: i32):
  ret %q
}
)") == R"(define @h(%c: i32, %d: i32) -> i32 {
^start:
  brif %c, ^join(1), ^join(0)

^join(%p: i32):
  %q = copy %p : (i32) -> i32
  ret %q
}
)");

  // ^a and ^b are empty blocks ending in equal brifs, which stay. The brif in ^d becomes a jump, and ^e then merges
  // into ^d, which jumps to itself.
  CHECK(rewrite(R"(define @loop(%c: i32) {
^start:
  brif %c, ^a, ^d

^a:
  brif %c, ^a, ^b

^b:
  brif %c, ^a, ^b

^d:
  brif %c, ^e, ^e

^e:
  jump ^d
}
)") == R"(define @loop(%c: i32) {
^start:
  brif %c, ^a, ^d

^a:
  brif %c, ^a, ^b

^b:
  brif %c, ^a, ^b

^d:
  jump ^d
}
)");
}
