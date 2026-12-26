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
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/jump.hpp"
#include "core/compile/ir_ssa/op.hpp"
#include "core/langs/ssa/lexer.hpp"
#include "core/langs/ssa/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "fuzz-asm.hpp"

namespace {
using namespace pepp::tc;

// Valid modules to mutate, since random text rarely forms one.
constexpr const char *function_seed = R"(define internal @f(%c: s8, ...) -> i16 attributes {section = ".text.f"} {
^start:
  %x = alloc 8 {align = 2, loc = ["f.c", 3, 5]} : (i16) -> i16
  %x.1 = load.s8 %x : (i16) -> i16
  %less = cmp.slt %x.1, undef : (i16, i16) -> i16
  store -3, @a+2 : (i16, i16) -> ()
  %r = call @"g-1"(%c, 2) : (s8, i16) -> i16
  jump ^loop(%r)

^loop(%i: i16):
  brif %less, ^loop(%i), ^done

^done:
  ret %r
}
)";
constexpr const char *module_seed = R"(target pep10
form ssa

!pair = { i8, i32 }

declare @take(i16 {byval = !pair}) -> !pair

@s = constant <{ i8 -128, [1 x i8] zeroinitializer, i32 undef, i16 @s+2, [2 x i8] c"a\x00" }> {align = 2}

define @give(%q: i16 {byval = !pair}) -> !pair {
^start:
  %r = call @take(%q) : (i16 {byval = !pair}) -> !pair
  switch %r, ^done, [1: ^bad]

^bad:
  trap

^done:
  ret %r
}
)";

struct Parsed {
  ssa::Module module;
  support::SourceFileTable sources;
  DiagnosticTable diag;

  explicit Parsed(std::string_view text) { ssa::parse(diag, module, sources, text); }
};

// The parser must not throw or crash on any text. If it reports no diagnostic, the printed module must round-trip.
void ParsesAnyText(const std::string &text) {
  fuzz_asm::print_input(text);
  const Parsed parsed(text);
  if (parsed.diag.count() != 0) return;
  const std::string printed = ssa::to_string(parsed.module, parsed.sources);
  const Parsed reread(printed);
  ASSERT_EQ(reread.diag.count(), 0u) << printed;
  ASSERT_EQ(ssa::to_string(reread.module, reread.sources), printed);
}

std::vector<std::string> fragments() {
  using std::to_underlying;
  std::vector<std::string> out = {"%a",  "%b",   "^a",   "^b",  "@f",    "@g",      "!t",           "i8",  "i16",
                                  "i32", "i64",  "s8",   "u8",  "f32",   "f64",     ".slt",         "0",   "1",
                                  "-1",  "0.1",  "Inf",  "loc", "align", "byval",   "NaN:0x1",      "ssa", "tac",
                                  "\n",  "rv32", "pep10", "\"a\\x00\""};
  for (auto i = to_underlying(ssa::Keyword::Target); i <= to_underlying(ssa::Keyword::Undef); ++i)
    out.emplace_back(ssa::to_string(ssa::Keyword{i}));
  for (auto i = to_underlying(ssa::Punct::LBrace); i <= to_underlying(ssa::Punct::RAngleBrace); ++i)
    out.emplace_back(ssa::to_string(ssa::Punct{i}));
  for (auto i = to_underlying(ssa::Op::Add); i <= to_underlying(ssa::Op::Nop); ++i)
    out.emplace_back(ssa::op_info(ssa::Op{i}).name);
  for (auto i = to_underlying(ssa::JumpOp::Ret); i <= to_underlying(ssa::JumpOp::Trap); ++i)
    out.emplace_back(ssa::jump_info(ssa::JumpOp{i}).name);
  // Make a third of the fragments spaces to separate tokens.
  out.insert(out.end(), out.size() / 2, " ");
  return out;
}

void ParsesFragments(const std::vector<std::string> &pieces) { ParsesAnyText(fuzz_asm::join(pieces)); }
} // namespace

// A seed with a diagnostic would leave the property untested.
TEST(SsaParserSeeds, ParseWithoutDiagnostics) {
  for (const char *seed : {function_seed, module_seed}) EXPECT_EQ(Parsed(seed).diag.count(), 0u) << seed;
}

FUZZ_TEST(SsaParser, ParsesAnyText)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096))
    .WithSeeds({{function_seed}, {module_seed}});
FUZZ_TEST(SsaParser, ParsesFragments)
    .WithDomains(fuzztest::VectorOf(fuzztest::ElementOf(fragments())).WithMaxSize(256));
