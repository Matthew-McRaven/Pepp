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

#include "core/compile/ir_ssa/transforms/lower_switches.hpp"
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

namespace {
// Returns the switch, cmp and brif lines of a printed function.
std::string switch_cmp_brif_lines(std::string_view text) {
  std::string ret;
  for (const auto part : std::views::split(text, '\n'))
    if (const std::string_view line(part.begin(), part.end());
        line.starts_with("  switch ") || line.contains(" = cmp.") || line.starts_with("  brif "))
      ret.append(line).push_back('\n');
  return ret;
}
} // namespace

TEST_CASE("IL switch lowering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // ^start drops only the case matching its default in block and argument. Its other cases become a chain, since 1, 2,
  // 3 and 11 fill 4 of 11 values. ^dense stays a switch, filling 4 of 10 since 65534 is -2 as an i16. ^wide becomes a
  // chain only for its width. ^none becomes a jump, since both cases match its default.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_module(R"(define @f(%x: i16, %w: i32) -> i16 {
^start:
  switch %x, ^dense(0), [1: ^one, 2: ^two, 1000: ^dense(0), 3: ^one, 11: ^two, 100: ^dense(5)]

^one:
  jump ^dense(1)

^two:
  jump ^dense(2)

^dense(%a: i16):
  switch %x, ^wide(%a), [-1: ^four, 65534: ^eight, 1: ^four, 7: ^eight]

^four:
  %b = add %a, 4 : (i16, i16) -> i16
  jump ^wide(%b)

^eight:
  %c = add %a, 8 : (i16, i16) -> i16
  jump ^wide(%c)

^wide(%d: i16):
  switch %w, ^none(%d), [65536: ^sixteen, 65537: ^sixteen, 65538: ^sixteen, 65539: ^sixteen]

^sixteen:
  %e = add %d, 16 : (i16, i16) -> i16
  jump ^none(%e)

^none(%r: i16):
  switch %x, ^end, [1: ^end, 2: ^end]

^end:
  ret %r
}
define @g(%x: i16) -> i16 {
^start:
  switch %x, ^none, [501: ^a, 2: ^b, 1000: ^c, 0: ^a, 503: ^c, 65436: ^d, 3: ^a, 500: ^b, 1: ^c, 504: ^d]

^a:
  ret 1

^b:
  ret 2

^c:
  ret 3

^d:
  ret 4

^none:
  ret 5
}
define @main() -> i16 {
^start:
  %a = call @f(11, 65538) : (i16, i32) -> i16
  %b = call @f(-2, 5) : (i16, i32) -> i16
  %h = mul %a, 100 : (i16, i16) -> i16
  %s0 = add %h, %b : (i16, i16) -> i16
  %c = call @g(2) : (i16) -> i16
  %s1 = add %s0, %c : (i16, i16) -> i16
  %d = call @g(503) : (i16) -> i16
  %s2 = add %s1, %d : (i16, i16) -> i16
  %e = call @g(502) : (i16) -> i16
  %s3 = add %s2, %e : (i16, i16) -> i16
  %i = call @g(-100) : (i16) -> i16
  %s4 = add %s3, %i : (i16, i16) -> i16
  %j = call @g(7) : (i16) -> i16
  %s5 = add %s4, %j : (i16, i16) -> i16
  ret %s5
}
)",
               module, sources);
  CHECK(run(module, "main").value().value == 1827);

  module.form = IlForm::SSA;
  for (const auto &fn : module.functions) {
    lower_switches(*fn);
    CHECK(verify(*fn, module).empty());
    CHECK(verify_form(*fn, module).empty());
  }
  CHECK(run(module, "main").value().value == 1827);
  CHECK(switch_cmp_brif_lines(to_string(*module.functions[0], module, sources)) ==
        R"(  %0 = cmp.eq %x, 1 : (i16, i16) -> i16
  brif %0, ^one, ^start.1
  switch %x, ^wide(%a), [65534: ^eight, -1: ^four, 1: ^four, 7: ^eight]
  %1 = cmp.eq %w, 65536 : (i32, i32) -> i32
  brif %1, ^sixteen, ^wide.1
  %2 = cmp.eq %x, 2 : (i16, i16) -> i16
  brif %2, ^two, ^start.2
  %3 = cmp.eq %x, 3 : (i16, i16) -> i16
  brif %3, ^one, ^start.3
  %4 = cmp.eq %x, 11 : (i16, i16) -> i16
  brif %4, ^two, ^start.4
  %5 = cmp.eq %x, 100 : (i16, i16) -> i16
  brif %5, ^dense(5), ^dense(0)
  %6 = cmp.eq %w, 65537 : (i32, i32) -> i32
  brif %6, ^sixteen, ^wide.2
  %7 = cmp.eq %w, 65538 : (i32, i32) -> i32
  brif %7, ^sixteen, ^wide.3
  %8 = cmp.eq %w, 65539 : (i32, i32) -> i32
  brif %8, ^sixteen, ^none(%d)
)");
  CHECK(switch_cmp_brif_lines(to_string(*module.functions[1], module, sources)) ==
        R"(  switch %x, ^start.1, [0: ^a, 1: ^c, 2: ^b, 3: ^a]
  switch %x, ^start.2, [500: ^b, 501: ^a, 503: ^c, 504: ^d]
  %0 = cmp.eq %x, 1000 : (i16, i16) -> i16
  brif %0, ^c, ^start.3
  %1 = cmp.eq %x, 65436 : (i16, i16) -> i16
  brif %1, ^d, ^none
)");
}
