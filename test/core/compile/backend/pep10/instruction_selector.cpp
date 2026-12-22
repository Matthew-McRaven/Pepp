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

#include "core/compile/backend/pep10/instruction_selector.hpp"
#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../../ssa/parse_function.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "frame_of.hpp"
#include "run_main.hpp"

namespace {
using namespace pepp::tc;

// Returns an assignment that puts every value of the function in memory.
ralloc::RegisterAssignment in_memory(const ssa::Function &fn) {
  return {std::vector<ralloc::RegisterID>(fn.tmps.size())};
}

// Returns Pep/10 source for the function, using the assignment's registers.
std::string select_source(const ssa::Function &fn, const ssa::Module &module,
                          const ralloc::RegisterAssignment &assignment) {
  const ssa::ControlFlowGraph cfg(fn);
  const ssa::BaseOffsets base_offsets(fn, cfg, ssa::UseDefLists(fn));
  const ssa::InstructionLiveness liveness(fn, ssa::Liveness(fn, cfg));
  AsmbContext ctx;
  Streamer<PepInstruction> streamer(ctx);
  backend::pep10::define_function_symbols(ctx, module);
  const auto labels = backend::pep10::create_slot_labels(frame_of(fn, module, in_memory(fn)), ctx);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  const backend::pep10::FunctionLoweringInfo info{.fn = fn,
                                                  .module = module,
                                                  .frame = frame,
                                                  .assignment = assignment,
                                                  .labels = labels,
                                                  .base_offsets = base_offsets,
                                                  .liveness = liveness};
  backend::pep10::InstructionSelector(info, streamer).select_function();
  backend::pep10::append_slot_equates(fn, module, frame, labels, streamer);
  return fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
}

// Selects instructions for the @main of the IL text with every value in memory, runs the program, and checks that A
// equals the IL interpreter's result.
void check_main(std::string_view il) {
  INFO(il);
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(il, module, sources);
  const i64 expected = ssa::run(module, "main").value().value();

  CHECK(run_main(select_source(fn, module, in_memory(fn))).a == static_cast<u16>(expected));
}
} // namespace

TEST_CASE("Pep/10 instruction selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  check_main(R"(define @main() -> i16 {
^start:
  ret 5
}
)");
  // The alloc gives the function a frame, so the prologue and epilogue adjust SP.
  check_main(R"(define @main() -> i16 {
^start:
  %x = alloc 4 {align = 2} : (i16) -> i16
  ret -3
}
)");

  // %e and %g exist only to keep %a and %b live past the copy to %d.
  constexpr std::string_view moves = R"(define @f(%a: i16, %b: i16, %c: i16) -> i16 {{
^start:
  %d = copy %c : (i16) -> i16
  %e = copy %a : (i16) -> i16
  %g = copy %b : (i16) -> i16
  ret {}
}}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   4,i
         LDWA    0x5A79,i
         STWA    0,s
         LDWA    0x9BCD,i
         STWA    2,s
         LDWA    0x1234,i
         CALL    f
         ADDSP   4,i
         RET
)";
  constexpr ralloc::RegisterID a = backend::pep10::register_a, x = backend::pep10::register_x, none{};
  // TmpID 0 is unused, and %a, %b, %c, %d, %e and %g follow. Under the first assignment, both registers hold live
  // values at the copy of %c.
  const std::array<std::vector<ralloc::RegisterID>, 3> assignments{{
      {none, x, a, none, none, none, none},
      {none, none, none, none, none, none, none},
      {none, a, none, none, x, none, none},
  }};
  constexpr std::array<std::pair<std::string_view, u16>, 3> returns{{{"%a", 0x1234}, {"%b", 0x5A79}, {"%d", 0x9BCD}}};
  for (const auto &[returned, expected] : returns) {
    ssa::Module module;
    support::SourceFileTable sources;
    const ssa::Function &fn = parse_function(fmt::format(fmt::runtime(moves), returned), module, sources);
    for (std::size_t i = 0; i < assignments.size(); ++i) {
      CAPTURE(returned, i);
      const auto source = std::string(caller) + select_source(fn, module, {assignments[i]});
      CHECK(run_main(source).a == expected);
    }
  }
}
