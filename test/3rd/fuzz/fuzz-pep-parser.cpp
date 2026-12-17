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
#include <memory>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include <fuzztest/fuzztest.h>
#include "fuzz-asm.hpp"
#include "fuzz-pep-program.hpp"

namespace {
// The parser must turn any text into IR plus diagnostics, without throwing or crashing.
void ParsesAnyText(const std::string &text, bool pep9) {
  fuzz_asm::print_input(text);
  const auto &dialect = pep9 ? ::pep::pep9::dialect() : ::pep::pep10::dialect();
  pepp::tc::AsmbContext ctx;
  pepp::tc::parser::PepParser parser(ctx, pepp::tc::support::SeekableData{text},
                                     std::make_shared<pepp::tc::MacroRegistry>(), dialect);
  pepp::tc::DiagnosticTable diag;
  parser.parse(diag);
}

void ParsesFragments(const std::vector<std::string> &fragments, bool pep9) {
  ParsesAnyText(fuzz_asm::join(fragments), pep9);
}

void ParsesStructuredPrograms(const std::vector<fuzz_asm::Line> &program, bool pep9) {
  ParsesAnyText(fuzz_pep::render(program, pep9), pep9);
}
} // namespace

FUZZ_TEST(PepParser, ParsesAnyText)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096), fuzztest::Arbitrary<bool>());
FUZZ_TEST(PepParser, ParsesFragments)
    .WithDomains(fuzztest::VectorOf(fuzztest::ElementOf(fuzz_asm::pep_fragments())).WithMaxSize(256),
                 fuzztest::Arbitrary<bool>());
FUZZ_TEST(PepParser, ParsesStructuredPrograms)
    .WithDomains(fuzz_asm::program_domain(), fuzztest::Arbitrary<bool>());
