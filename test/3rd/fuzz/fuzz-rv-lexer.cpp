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
#include "core/langs/asmb_riscv/lexer.hpp"
#include "fuzz-asm.hpp"

namespace {
void LexesAnyText(const std::string &text) { fuzz_asm::lexes_to_eof(text, pepp::tc::asmb_riscv::lexer_options()); }

void LexesFragments(const std::vector<std::string> &fragments) { LexesAnyText(fuzz_asm::join(fragments)); }
} // namespace

FUZZ_TEST(RiscvLexer, LexesAnyText).WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096));
FUZZ_TEST(RiscvLexer, LexesFragments)
    .WithDomains(fuzztest::VectorOf(fuzztest::ElementOf(fuzz_asm::rv_fragments())).WithMaxSize(256));
