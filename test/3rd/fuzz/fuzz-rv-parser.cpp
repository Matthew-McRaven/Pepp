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
#include <fuzztest/fuzztest.h>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "fuzz-asm.hpp"
#include "fuzz-rv-program.hpp"

namespace {
// The parser must turn any text into IR plus diagnostics, without throwing or crashing.
void ParsesAnyText(const std::string &text) {
  fuzz_asm::print_input(text);
  pepp::tc::asmb::Context ctx;
  pepp::tc::asmb_riscv::Parser parser(ctx, pepp::tc::support::SeekableData{text});
  pepp::tc::DiagnosticTable diag;
  parser.parse(diag);
}

void ParsesFragments(const std::vector<std::string> &fragments) { ParsesAnyText(fuzz_asm::join(fragments)); }

void ParsesStructuredPrograms(const std::vector<fuzz_asm::Line> &program) { ParsesAnyText(fuzz_rv::render(program)); }
} // namespace

FUZZ_TEST(RiscvParser, ParsesAnyText).WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096));
FUZZ_TEST(RiscvParser, ParsesFragments)
    .WithDomains(fuzztest::VectorOf(fuzztest::ElementOf(fuzz_asm::rv_fragments())).WithMaxSize(256));
FUZZ_TEST(RiscvParser, ParsesStructuredPrograms).WithDomains(fuzz_asm::program_domain());
