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
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string>
#include <string_view>
#include <vector>
#include "../../ssa/parse_function.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "frame_of.hpp"
#include "run_main.hpp"

namespace {
// Selects instructions for the @main of the IL text with every value in memory, runs the program, and checks that A
// equals the IL interpreter's result.
void check_main(std::string_view il) {
  using namespace pepp::tc;
  INFO(il);
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(il, module, sources);
  const i64 expected = ssa::run(module, "main").value().value();

  const ralloc::RegisterAssignment assignment{std::vector<ralloc::RegisterID>(fn.tmps.size())};
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  AsmbContext ctx;
  Streamer<PepInstruction> streamer(ctx);
  backend::pep10::define_function_symbols(ctx, module);
  backend::pep10::InstructionSelector(fn, module, frame, streamer).select_function();
  const auto source = fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
  CHECK(run_main(source).a == static_cast<u16>(expected));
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
}
