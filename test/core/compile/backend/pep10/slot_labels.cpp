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

#include "core/compile/backend/pep10/slot_labels.hpp"
#include <catch/catch.hpp>
#include <string>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/ssa/parser.hpp"
#include "frame_of.hpp"

TEST_CASE("Pep/10 slot labels", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  using namespace pepp::tc;

  ssa::Module module;
  support::SourceFileTable sources;
  DiagnosticTable diag;
  ssa::parse(diag, module, sources, R"(define @f(%n: i16, %m: i16) {
^start:
  %i = alloc 2 {align = 2} : (i16) -> i16
  store %n, %i : (i16, i16) -> ()
  ret
}

define @g(%n: i16, %m: i16) {
^start:
  %i = alloc 2 {align = 2} : (i16) -> i16
  store %n, %i : (i16, i16) -> ()
  ret
}
)");
  REQUIRE(diag.count() == 0);
  REQUIRE(module.functions.size() == 2);

  AsmbContext ctx;
  StreamerBase streamer(ctx);
  for (const auto &fn : module.functions) {
    ralloc::RegisterAssignment assignment{std::vector<ralloc::RegisterID>(fn->tmps.size())};
    const auto labels = backend::pep10::create_slot_labels(frame_of(*fn, module, assignment), ctx);
    // The parser numbers %n and %m as temporaries 1 and 2.
    assignment.registers[1] = backend::pep10::register_a;
    backend::pep10::append_slot_equates(*fn, module, frame_of(*fn, module, assignment), labels, streamer);
    CHECK(labels[2]->value->value()() == 4);
  }
  // create_slot_labels() creates three labels per function, and append_slot_equates() skips %n's, since %n is in A.
  const std::vector<std::string> expected{".L1:     .EQUATE 4           ;m", ".L2:     .EQUATE 0           ;i",
                                          ".L4:     .EQUATE 4           ;m", ".L5:     .EQUATE 0           ;i"};
  CHECK(format_source(pep::pep10::dialect(), ctx.lines()) == expected);
}
