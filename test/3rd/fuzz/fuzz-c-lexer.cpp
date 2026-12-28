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
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fuzztest/fuzztest.h>
#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/pp_number.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fuzz-asm.hpp"

namespace {
using namespace pepp::tc;
using namespace pepp::tc::c;

std::atomic<std::size_t> inputs_run = 0;
// Reports the input count at exit. FuzzTest prints its own periodic statistics in fuzzing mode.
const int report_registered = std::atexit([] { std::fprintf(stderr, "CLexer inputs run: %zu\n", inputs_run.load()); });

// The lexer must consume every byte, never emit more than one token per byte, and end in Eof.
void LexText(const std::string &text) {
  fuzz_asm::print_input(text);
  inputs_run++;
  CompileContext ctx(rv32_data_layout());
  Lexer lexer(ctx);
  lexer.open(text, ctx.long_arena());
  // One token per input byte, a synthesized final newline, and EOF.
  const auto max_tokens = text.size() + 2;
  std::size_t count = 0;
  Token *tok = nullptr;
  do {
    tok = lexer.next_token();
    ASSERT_NE(tok, nullptr);
    ASSERT_LT(++count, max_tokens + 1);
  } while (!tok->is_eof());
  EXPECT_FALSE(lexer.input_remains());
}

const std::vector<std::string> &fragments() {
  static const std::vector<std::string> out = {
      "int", "unsigned", "_Bool", "L", "u8", "U", "u", "x", "_a", "\\u00e9", "\\\n", "\n", " ", "\t", "/*", "*/", "//",
      "\"", "'", "\\", "\\x", "\\0", "\\u", "\\U", "0x", "0b", "0", "1", "9", ".", "e", "E", "p", "P", "+", "-", "'",
      "<<=", ">>=", "...", "->", "++", "--", "&&", "||", "##", "#", "%:", "%:%:", "<:", ":>", "<%", "%>", "(", ")", "{", "}",
      "[", "]", ";", ",", "?", ":", "~", "!", "=", "==", "ull", "LL", "wb", "f", "\xe2\x82\xac", "\xff", std::string(1, '\0')};
  return out;
}

// Concatenates fragments with no separator, so adjacent pieces can form multi-character tokens.
void LexFragments(const std::vector<std::string> &pieces) {
  std::string text;
  for (const auto &piece : pieces) text += piece;
  LexText(text);
}

void ReadSourceElement(const std::string &input) {
  for (const char quote : {'"', '\''}) {
    std::string_view rest = input;
    const auto element = read_source_element(rest, quote);
    const bool at_boundary = input.empty() || input.front() == '\n' || input.front() == quote;
    ASSERT_EQ(element.has_value(), !at_boundary);
    const auto text = element ? element->text : std::string_view{};
    ASSERT_EQ(text.empty(), at_boundary);
    ASSERT_TRUE(input.starts_with(text));
    EXPECT_EQ(rest, std::string_view(input).substr(text.size()));
  }
}

void MeasurePPNumber(const std::string &text) {
  const auto length = pp_number_length(text, LangStandard::C23);
  ASSERT_LE(length, text.size());
  if (length == 0) return;
  const auto first_digit = text.starts_with('.') ? 1u : 0u;
  ASSERT_GT(length, first_digit);
  EXPECT_TRUE(bits::is_ascii_digit(text[first_digit]));
}
} // namespace

FUZZ_TEST(CLexer, LexText)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096))
    .WithSeeds({{"int x = 0x1p-3 + 'a' + L\"s\\n\"; /* c */ // d\n#define A(x) x##x\n"}});

FUZZ_TEST(CLexer, LexFragments)
    .WithDomains(fuzztest::VectorOf(fuzztest::ElementOf(fragments())).WithMaxSize(256));

FUZZ_TEST(CLexer, ReadSourceElement)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(16))
    .WithSeeds({{"\\"}, {"\xE2\x82"}, {"\\u{41"}, {"\\x{41"}, {"\\\n"}});

FUZZ_TEST(CLexer, MeasurePPNumber)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(16))
    .WithSeeds({{"1e+2"}, {".5"}, {"1'_a"}, {"1\\u00CEe+2"}});
