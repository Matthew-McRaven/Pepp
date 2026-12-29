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
#include "core/compile/ir_tac/transforms/inline_functions.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::tac;
using pepp::tc::remarks::FunctionRecord;

// Returns the record of each function of the text remaining after the inline pass.
std::vector<FunctionRecord> run_inline(std::string_view text) {
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_module(text, module, sources);
  auto log = run_module_pass(module, sources, pepp::tc::Pass::InlineFunctions, TACForm::SSA);
  return std::move(log.runs.back().functions);
}
} // namespace

TEST_CASE("IL inlining removes the code after a call that never returns",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto functions = run_inline(R"(define @main(%x: i16) -> i16 {
^start:
  call @spin() : () -> ()
  ret %x
}
define internal @spin() {
^start:
  jump ^loop
^loop:
  jump ^loop
}
)");
  CHECK_FALSE(functions[0].text->contains("ret"));
}

TEST_CASE("IL inlining of aggregate arguments and results", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto functions = run_inline(R"(!pair = {i16, i16}
declare @sink(i16)
@zero = global <{i16 0, i16 0}>

define @main(%p: i16) {
^start:
  call @by(%p) {loc = ["f.c", 3, 7]} : (i16 {byval = !pair}) -> ()
  %r = call @pick(%p) {loc = ["f.c", 4, 1]} : (i16) -> !pair
  call @sink(%r) {loc = ["f.c", 5, 1]} : (i16) -> ()
  call @drop() : () -> !pair
  ret
}

define internal @by(%q: i16 {byval = !pair}) { ^start: ret }

define internal @pick(%c: i16) -> !pair {
^start:
  %own = alloc 4 {align = 2} : (i16) -> i16
  brif %c, ^left, ^right
^left: ret %own
^right: ret @zero
}
define internal @drop() -> !pair { ^start: ret @zero }
)");
  const auto &caller = functions[0];
  CHECK(counter_value(caller, InlineFunctionsCounter::CallsInlined) == 3);
  // Blits copy the byval argument and the value returned by each ret of @pick.
  CHECK(caller.counters[opcode_counter(Opcode::Blit)] == 3);
  // The slots are for the byval copy, %own and the result of @pick, but nothing for the unused result of @drop.
  CHECK(caller.counters[opcode_counter(Opcode::Alloc)] == 3);
  // Only the allocs lack a location. The pass must give each blit and copy the call's, since the callees have none.
  CHECK(counter_value(caller, TACCounter::MissingLocations) == 3);
}

TEST_CASE("IL inlining keeps calls it cannot copy", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto functions = run_inline(R"(!pair = {i16, i16}
!triple = {i16, i16, i16}
!huge = {[16777216 x i8]}

define @main(%n: i16) {
^start:
  call @self() : () -> ()
  call @merged() : () -> ()
  call @var(%n) : (i16) -> ()
  call @dynamic(%n) : (i16) -> ()
  call @framed() : () -> ()
  call @big(%n) : (i16 {byval = !huge}) -> ()
  call @wide(%n) : (i16) -> ()
  call @extended(%n) : (u16) -> ()
  call @other(%n) : (i16 {byval = !triple}) -> ()
  ret
}

define internal @self() { ^start: call @self() : () -> () ret }
define common @merged() { ^start: ret }
define internal @var(%n: i16, ...) { ^start: ret }
define internal @dynamic(%n: i16) { ^start: %p = alloc %n {align = 2} : (i16) -> i16 ret }
define internal @framed() {
^start: jump ^body
^body: %p = alloc 2 {align = 2} : (i16) -> i16
  ret
}
define internal @big(%q: i16 {byval = !huge}) { ^start: ret }
define internal @wide(%x: i32) { ^start: ret }
define internal @extended(%x: i16) { ^start: ret }
define internal @other(%q: i16 {byval = !pair}) { ^start: ret }
)");
  CHECK(functions.size() == 10);
  const auto &caller = functions[0];
  CHECK(counter_value(caller, InlineFunctionsCounter::CallsInlined) == 0);
  using enum InlineFunctionsRemark;
  CHECK(remark_names<InlineFunctionsRemark>(caller) == std::vector{Recursive, CommonLinkage, Variadic, DynamicAlloc,
                                                                   DynamicAlloc, AggregateTooLarge, SignatureMismatch,
                                                                   SignatureMismatch, SignatureMismatch});
}

TEST_CASE("IL inlining applies the cost threshold and removes inlined internal functions",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto stores = [](std::string_view value, int count) {
    std::string ret;
    for (int i = 0; i < count; ++i) ret += "  store " + std::string(value) + ", @total : (i16, i16) -> ()\n";
    return ret;
  };
  // @slots costs the threshold of 15. @costly and @once cost 16. The (u16) call in @twice is kept, so @mixed stays.
  const std::string costly_body = stores("%x", 16) + "ret }\n";
  const std::string text = R"(@total = global <{i16 0}>

define @main(%x: i16) -> i16 {
^start:
  %a = call @twice(%x) : (i16) -> i16
  %b = call @twice(%a) : (i16) -> i16
  %c = call @taken(%b) : (i16) -> i16
  %d = call @mixed(%c) : (i16) -> i16
  store @taken, @total : (i16, i16) -> ()
  call @slots(%d) : (i16) -> ()
  call @costly(%d) : (i16) -> ()
  call @once(%d) : (i16) -> ()
  ret %d
}
define internal @twice(%x: i16) -> i16 { ^start: %r = call @mixed(%x) : (u16) -> i16 ret %r }
define internal @mixed(%x: i16) -> i16 { ^start: ret %x }
define internal @taken(%x: i16) -> i16 { ^start: ret %x }
define @a(%x: i16) -> i16 { ^start: %r = call @b(%x) : (i16) -> i16 ret %r }
define internal @b(%x: i16) -> i16 { ^start: %r = call @c(%x) : (i16) -> i16 ret %r }
define internal @c(%x: i16) -> i16 { ^start: ret %x }
define @slots(%x: i16) {
^start:
  %p = alloc 2 {align = 2} : (i16) -> i16
  %y = copy %x : (i16) -> i16
  store %y, %p : (i16, i16) -> ()
  %v = load %p : (i16) -> i16
)" + stores("%v", 15) + "ret }\ndefine @costly(%x: i16) { ^start:\n" +
                           costly_body + "define internal @once(%x: i16) { ^start:\n" + costly_body;
  const auto functions = run_inline(text);
  const auto names = functions | std::views::transform(&FunctionRecord::name);
  REQUIRE(std::ranges::equal(names, std::vector<std::string>{"main", "mixed", "taken", "a", "slots", "costly"}));
  std::vector<std::string> missed;
  for (const auto &remark : functions[0].remarks) {
    const auto &info = remark_info(pepp::tc::Pass::InlineFunctions, remark.name);
    if (info.type == pepp::tc::remarks::RemarkType::Missed) missed.push_back(format_message(remark, info));
  }
  CHECK(missed == std::vector<std::string>{"@costly not inlined because its cost 16 exceeds the threshold 15"});
  CHECK(counter_value(functions[0], InlineFunctionsCounter::CallsInlined) == 6);
  // The count includes the call of @c inlined into @b.
  CHECK(counter_value(functions[3], InlineFunctionsCounter::CallsInlined) == 2);
}

TEST_CASE("IL inlining gives each copy the scope of the call", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::support::DebugScopeID;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_module(R"(define @main(%x: i16) -> i16 {
^start:
  %r = call @twice(%x) {loc = ["f.c", 9, 1]} : (i16) -> i16
  ret %r {loc = ["f.c", 10, 1]}
}
define internal @twice(%n: i16) -> i16 {
^start:
  %a = add %n, 1 {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %b = add %a, %n : (i16, i16) -> i16
  ret %b {loc = ["f.c", 3, 1]}
}
)",
               module, sources);
  const DebugScopeID call_scope{1}, callee_scope{2};
  Function &caller = *module.functions[0];
  caller.locations[1].scope = call_scope;
  for (auto &location : module.functions[1]->locations | std::views::drop(1)) location.scope = callee_scope;
  run_module_pass(module, sources, pepp::tc::Pass::InlineFunctions, TACForm::SSA);

  std::vector<pepp::tc::support::DebugLocation> copies;
  for (const Block *block : caller.blocks)
    for (const Ins &ins : block->ins)
      if (ins.op.opcode == Opcode::Add) copies.push_back(caller.locations[ins.location().value]);
  REQUIRE(copies.size() == 2);
  CHECK(copies[0].source.physical_line() == 2);
  CHECK(copies[0].scope == call_scope);
  CHECK(copies[1] == pepp::tc::support::DebugLocation{});
}
