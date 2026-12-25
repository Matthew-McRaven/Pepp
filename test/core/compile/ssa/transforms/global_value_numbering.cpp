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

#include "core/compile/ir_ssa/transforms/global_value_numbering.hpp"
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord number_values(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::GlobalValueNumbering);
}

// Returns the operand of each ret, in block order.
std::vector<std::string> ret_operands(std::string_view text) {
  constexpr std::string_view prefix = "  ret ";
  std::vector<std::string> operands;
  for (const auto part : std::views::split(text, '\n'))
    if (const std::string_view line(part.begin(), part.end()); line.starts_with(prefix))
      operands.emplace_back(line.substr(prefix.size()));
  return operands;
}
} // namespace

TEST_CASE("IL global value numbering replaces instructions", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  struct Row {
    std::string_view body, expected;
  };
  const Row rows[] = {
      {"%a = copy %x : (i16) -> i16 %r = copy %a : (i16) -> i16", "%x"},
      {"%a = add 1, 2 : (i16, i16) -> i16 %r = mul %a, 2 : (i16, i16) -> i16", "6"},
      {"%r = div 6, 0 : (i16, i16) -> i16", "%r"},
      {"%r = cmp.eq %x, %x : (i16, i16) -> i16", "1"},
      {"%r = add %x, 0 : (i16, i16) -> i16", "%x"},
      {"%r = and %x, %x : (i16, i16) -> i16", "%x"},
      {"%r = mul %x, 65536 : (i16, i16) -> i16", "0"},
      {"%r = and %x, 0 : (i16, i16) -> i16", "0"},
      {"%m = add %x, -1 : (i16, i16) -> i16 %r = add %x, 65535 : (i16, i16) -> i16", "%m"},
      {"%m = add %x, -1 : (i16, i16) -> i16 %r = sub %x, 1 : (i16, i16) -> i16", "%m"},
      {"%m = add %x, 7 : (i16, i16) -> i16 %o = add %x, 3 : (i16, i16) -> i16 "
       "%r = add %o, 4 : (i16, i16) -> i16",
       "%m"},
      {"%o = add %x, 3 : (i16, i16) -> i16 %r = sub %o, 3 : (i16, i16) -> i16", "%x"},
      {"%m = and %x, 8 : (i16, i16) -> i16 %w = and %x, 12 : (i16, i16) -> i16 "
       "%r = and %w, 10 : (i16, i16) -> i16",
       "%m"},
      {"%m = add %x, %y : (i16, i16) -> i16 %r = add %y, %x : (i16, i16) -> i16", "%m"},
      {"%m = cmp.eq %x, %y : (i16, i16) -> i16 %r = cmp.eq %y, %x : (i16, i16) -> i16", "%m"},
      // Two reads of undef may differ, so the pass neither replaces undef nor moves it.
      {"%r = copy undef : (i16) -> i16", "%r"},
      {"%r = and undef, undef : (i16, i16) -> i16", "%r"},
      {"%m = add undef, 3 : (i16, i16) -> i16 %v = add undef, 1 : (i16, i16) -> i16 "
       "%r = add %v, 2 : (i16, i16) -> i16",
       "%r"},
      {"%a = load %p {volatile} : (i16) -> i16 %r = load %p {volatile} : (i16) -> i16", "%r"},
      {"%u = load.u8 %p : (i16) -> i16 %r = ext.u8 %u : (i16) -> i16", "%u"},
      {"%u = load.u8 %p : (i16) -> i16 %r = and %u, 255 : (i16, i16) -> i16", "%u"},
      {"%s = load.s8 %p : (i16) -> i16 %r = ext.s8 %s : (i16) -> i16", "%s"},
      {"%s = load.s8 %p : (i16) -> i16 %r = ext.u8 %s : (i16) -> i16", "%r"},
      // The verifier rejects the trunc if %u, an i16, replaces %e.
      {"%u = load.u8 %p : (i16) -> i16 %e = ext.u16 %u : (i16) -> i32 %r = trunc %e : (i32) -> i16", "%r"},
  };
  for (const auto &[body, expected] : rows) {
    INFO(body);
    const std::string text = "define @f(%x: i16, %y: i16, %p: i16) -> i16 { ^start: " + std::string(body) + " ret %r }";
    CHECK(ret_operands(*number_values(text).text) == std::vector{std::string(expected)});
  }

  const auto record = number_values("define @n(%x: i16) -> i16 { ^start: %a = add 1, 2 : (i16, i16) -> i16 "
                                    "%b = add %x, 0 : (i16, i16) -> i16 %c = add %b, 3 : (i16, i16) -> i16 "
                                    "%r = add %c, 4 : (i16, i16) -> i16 ret %r }");
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsFolded) == 1);
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsSimplified) == 1);
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsReassociated) == 1);
}

TEST_CASE("IL global value numbering merges across blocks and replaces parameters",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // ^right precedes ^left in reverse postorder, so %a and %m merge into %b and %n.
  const auto record = number_values(R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
^start:
  %k = copy 8 : (i16) -> i16
  brif %c, ^left, ^right
^left:
  %a = add %p, 4 {loc = ["f.c", 1, 1]} : (i16, i16) -> i16
  %m = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  store %m, %a : (i16, i16) -> ()
  jump ^join(%a, undef)
^right:
  %b = add %p, 4 {loc = ["f.c", 3, 1]} : (i16, i16) -> i16
  %n = add %y, %x {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  store %n, %b : (i16, i16) -> ()
  jump ^join(%b, undef)
^join(%addr: i16, %z: i16):
  jump ^loop(%k, 0, %x, %y, %x, %x, %x)
^loop(%inv: i16, %i: i16, %l: i16, %l.1: i16, %d: i16, %d.1: i16, %r: i16):
  %r.1 = copy %r : (i16) -> i16
  %i.1 = add %i, %inv : (i16, i16) -> i16
  %more = cmp.slt %i.1, %addr : (i16, i16) -> i16
  brif %more, ^loop(%inv, %i.1, %l.1, %l, %i.1, %i.1, %r.1), ^done
^done:
  store %z, %addr : (i16, i16) -> ()
  store %r, %addr : (i16, i16) -> ()
  ret %d.1
^dead:
  jump ^join(%c, %k)
}
)");
  CHECK(*record.text == R"(define @f(%p: i16, %x: i16, %y: i16, %c: i16) -> i16 {
^start:
  %k = copy 8 : (i16) -> i16
  brif %c, ^left, ^right

^left:
  %a = add %p, 4 {loc = ["f.c", 1, 1]} : (i16, i16) -> i16
  %m = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  store %n, %b : (i16, i16) -> ()
  jump ^join(%b, undef)

^right:
  %b = add %p, 4 : (i16, i16) -> i16
  %n = add %x, %y {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  store %n, %b : (i16, i16) -> ()
  jump ^join(%b, undef)

^join(%addr: i16, %z: i16):
  jump ^loop(8, 0, %x, %y, %x, %x, %x)

^loop(%inv: i16, %i: i16, %l: i16, %l.1: i16, %d: i16, %d.1: i16, %r: i16):
  %r.1 = copy %x : (i16) -> i16
  %i.1 = add %i, 8 : (i16, i16) -> i16
  %more = cmp.slt %i.1, %b : (i16, i16) -> i16
  brif %more, ^loop(8, %i.1, %l.1, %l, %i.1, %i.1, %x), ^done

^done:
  store %z, %b : (i16, i16) -> ()
  store %x, %b : (i16, i16) -> ()
  ret %d

^dead:
  jump ^join(%c, 8)
}
)");
  CHECK(counter_value(record, GlobalValueNumberingCounter::InstructionsMerged) == 2);
  CHECK(counter_value(record, GlobalValueNumberingCounter::CopiesReplaced) == 2);
  CHECK(counter_value(record, GlobalValueNumberingCounter::BlockParamsReplaced) == 4);
  CHECK_NOTHROW(run_pass(*record.text, pepp::tc::Pass::GlobalCodeMotion, IlForm::SSADominanceBroken));
}

TEST_CASE("IL global value numbering uses branch conditions and folds jumps",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // ^join has two incoming edges, so it gets no fact about %w.
  const auto facts_record = number_values(R"(define @h(%x: i16, %y: i16, %z: i16, %w: i16) -> i16 {
^start:
  %c = cmp.eq %x, 5 : (i16, i16) -> i16
  brif %c, ^five, ^other
^five:
  %a = add %x, %c : (i16, i16) -> i16
  ret %a
^other:
  switch %y, ^default, [7: ^seven]
^seven:
  %s = add %y, %c : (i16, i16) -> i16
  ret %s
^default:
  %n = cmp.eq %z, 0 : (i16, i16) -> i16
  brif %n, ^zero, ^nonzero
^zero:
  brif %w, ^nil, ^join
^nil:
  ret %z
^nonzero:
  %t = cmp.ne %z, 0 : (i16, i16) -> i16
  brif %z, ^last, ^join
^last:
  ret %t
^join:
  ret %w
}
)");
  CHECK(ret_operands(*facts_record.text) == std::vector<std::string>{"6", "7", "0", "1", "%w"});
  CHECK(counter_value(facts_record, GlobalValueNumberingCounter::JumpsFolded) == 1);
  CHECK(counter_value(facts_record, GlobalValueNumberingCounter::EqualitiesPropagated) == 5);
  CHECK_NOTHROW(run_pass(*facts_record.text, pepp::tc::Pass::GlobalCodeMotion, IlForm::SSADominanceBroken));

  // 65536 is 0 in i16. %i merges into %j, and folding the brif on %e makes ^no unreachable, so %j moves to ^start.
  const auto jumps_record = number_values(R"(define @j(%x: i16) -> i16 {
^start:
  %k = copy 8 : (i16) -> i16
  switch %k, ^never, [8: ^eight]
^never:
  ret 0
^eight:
  %w = copy 65536 : (i32) -> i32
  brif %w, ^wide, ^never
^wide:
  %e = cmp.eq %x, %x : (i16, i16) -> i16
  brif %e, ^yes, ^no
^yes:
  %i = add %x, 100 : (i16, i16) -> i16
  ret %i
^no:
  %j = add %x, 100 : (i16, i16) -> i16
  ret %j
}
)");
  CHECK(ret_operands(*jumps_record.text) == std::vector<std::string>{"0", "%j", "%j"});
  CHECK(jumps_record.text->contains("  %j = add %x, 100 : (i16, i16) -> i16\n  jump ^eight\n"));
  CHECK(jumps_record.text->contains("  jump ^wide\n"));
  CHECK(counter_value(jumps_record, GlobalValueNumberingCounter::JumpsFolded) == 3);
  CHECK_NOTHROW(run_pass(*jumps_record.text, pepp::tc::Pass::GlobalCodeMotion, IlForm::SSADominanceBroken));
}
