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
#include "core/compile/backend/pep10/peephole.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "fmt/ranges.h"

using namespace pepp::tc;

namespace {
// Returns the source of one function after the peephole pass.
std::string optimize(std::string_view source) {
  AsmbContext ctx;
  DiagnosticTable diag;
  auto p = parser::PepParser(ctx, support::SeekableData{source});
  p.parse(diag);
  REQUIRE(diag.count() == 0);
  MachineFunction *function = ctx.make_function(0);
  backend::pep10::run_peephole(*function, ctx);
  return fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), function->lines), "\n"));
}
} // namespace

TEST_CASE("Pep/10 peephole combines adjacent stack adjustments",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // NOTA keeps the pairs apart.
  CHECK(optimize(R"(         SUBSP   2,i
         SUBSP   4,i
         NOTA
         ADDSP   6,i
         SUBSP   2,i
         NOTA
         ADDSP   2,i
         SUBSP   6,i
         NOTA
         ADDSP   4,i
         SUBSP   4,i
         NOTA
         ADDSP   size,i
         ADDSP   2,i
size:    .EQUATE 2)") == R"(         SUBSP   6,i
         NOTA
         ADDSP   4,i
         NOTA
         SUBSP   4,i
         NOTA
         NOTA
         ADDSP   size,i
         ADDSP   2,i
size:    .EQUATE 2)");
}
