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
#include "core/compile/ir_ssa/transforms/promote.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL slot promotion", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Parses one function, runs promote() on it, and returns the error messages and the printed text. Also
  // stores the function's counters and remarks in the caller's record, if any.
  const auto rewrite = [](std::string_view text, pepp::tc::observe::FunctionRecord *record = nullptr) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    PassContext context(sources, {pepp::tc::Pass::Promote});
    context.start_pass(pepp::tc::Pass::Promote);
    std::vector<std::string> messages;
    for (const VerifierError &error : promote(fn, module, &context))
      messages.push_back(to_string(error.code, error.argument));
    CHECK(verify(fn, module).empty());
    if (record) *record = record_pass(context, pepp::tc::Pass::Promote, module);
    return std::pair{messages, to_string(fn, module, sources)};
  };

  // The call takes the address in %p, and the load and store of %m differ in size.
  pepp::tc::observe::FunctionRecord record;
  const auto [messages, text] = rewrite(R"(define @f(%v: f32) -> i32 {
^start:
  %x = alloc 4 {align = 4} : (i16) -> i16
  %h = alloc 2 {align = 2} : (i16) -> i16
  %f = alloc 4 {align = 4} : (i16) -> i16
  %p = alloc 2 {align = 2} : (i16) -> i16
  %m = alloc 4 {align = 4} : (i16) -> i16
  store 1, %x : (i32, i16) -> ()
  store 2, %h : (i16, i16) -> ()
  store %v, %f : (f32, i16) -> ()
  store 3, %p : (i16, i16) -> ()
  store 4, %m : (i32, i16) -> ()
  call @g(%p) : (i16) -> ()
  %a = load %x : (i16) -> i32
  %b = load.s16 %h : (i16) -> i32
  %c = load %f : (i16) -> i32
  %d = load.s16 %m : (i16) -> i32
  ret %a
}
)",
                                        &record);
  CHECK(messages.empty());
  CHECK(counter_value(record, PromoteCounter::SlotsPromoted) == 3);
  const auto remark_names = record.remarks | std::views::transform(&pepp::tc::observe::Remark::name);
  CHECK(std::ranges::equal(remark_names, std::vector<std::string>{"SlotEscapes", "SlotMixedSizes"}));
  CHECK(text == R"(define @f(%v: f32) -> i32 {
^start:
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  %p = alloc 2 {align = 2} : (i16) -> i16
  %m = alloc 4 {align = 4} : (i16) -> i16
  %x = copy 1 : (i32) -> i32
  %h = copy 2 : (i16) -> i16
  %f = copy %v : (f32) -> f32
  store 3, %p : (i16, i16) -> ()
  store 4, %m : (i32, i16) -> ()
  call @g(%p) : (i16) -> ()
  %a = copy %x : (i32) -> i32
  %b = ext.s16 %h : (i16) -> i32
  %c = bitcast %f : (f32) -> i32
  %d = load.s16 %m : (i16) -> i32
  ret %a
}
)");

  // Nothing stores to %s, so promote() returns an error without changing the function.
  const std::string_view never_stored = R"(define @g() -> i32 {
^start:
  %s = alloc 4 {align = 4} : (i16) -> i16
  %a = load %s : (i16) -> i32
  ret %a
}
)";
  const auto [errors, unchanged] = rewrite(never_stored);
  CHECK(errors == std::vector{to_string(VerifierErrorCode::Slot_NeverStored, "s")});
  CHECK(unchanged == never_stored);

  // A volatile store leaves its slot, and the load from it, in memory.
  const std::string_view volatile_slot = R"(define @h() -> i16 {
^start:
  %v = alloc 2 {align = 2} : (i16) -> i16
  store 1, %v {volatile} : (i16, i16) -> ()
  %a = load %v : (i16) -> i16
  ret %a
}
)";
  const auto [volatile_errors, volatile_text] = rewrite(volatile_slot);
  CHECK(volatile_errors.empty());
  CHECK(volatile_text == volatile_slot);

  // The path from ^start to ^end loads %s before any store, so promote() replaces the alloc with a copy of undef.
  const auto [undef_errors, undef_text] = rewrite(R"(define @k(%c: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16
  brif %c, ^then, ^end

^then:
  store 1, %s : (i16, i16) -> ()
  jump ^end

^end:
  %a = load %s : (i16) -> i16
  ret %a
}
)");
  CHECK(undef_errors.empty());
  CHECK(undef_text == R"(define @k(%c: i16) -> i16 {
^start:
  %s = copy undef : (i16) -> i16
  brif %c, ^then, ^end

^then:
  %s = copy 1 : (i16) -> i16
  jump ^end

^end:
  %a = copy %s : (i16) -> i16
  ret %a
}
)");
}
