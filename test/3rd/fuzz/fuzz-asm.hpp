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
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fuzztest/fuzztest.h>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "core/arch/pepx/asmb/pep_dialect.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/langs/asmb/parse/lexer.hpp"
#include "lex_all.hpp"

namespace fuzz_asm {
// Prints the text under test to stderr when FUZZ_PRINT_INPUT is set, so a replayed failure shows its source.
inline void print_input(const std::string &text) {
  if (!std::getenv("FUZZ_PRINT_INPUT")) return;
  std::fputs("=== Input ===\n", stderr);
  std::fwrite(text.data(), 1, text.size(), stderr);
  std::fputs("\n=== End input ===\n", stderr);
}

// Concatenates fragments with no separator, so neighbors can merge into multi-character tokens.
inline std::string join(const std::vector<std::string> &fragments) {
  std::string text;
  for (const auto &fragment : fragments) text += fragment;
  return text;
}

// Must reach Eof within two tokens per input byte, plus four for the boundary tokens.
inline void lexes_to_eof(const std::string &text, pepp::tc::asmb::LexerOptions options) {
  print_input(text);
  pepp::tc::asmb::Lexer lexer(pepp::tc::support::SeekableData{text}, std::move(options));
  const auto max_tokens = 2 * text.size() + 4;
  if (!lex_all(lexer, max_tokens).back().is_eof()) FAIL() << "No Eof after " << max_tokens << " tokens";
}

// A line of assembly, given as random numbers that the fuzzer can shrink.
struct Line {
  std::optional<uint8_t> label;
  uint32_t kind;
  uint32_t which;
  std::vector<uint32_t> choices;
};

inline auto line_domain() {
  return fuzztest::StructOf<Line>(fuzztest::OptionalOf(fuzztest::Arbitrary<uint8_t>()),
                                  fuzztest::Arbitrary<uint32_t>(), fuzztest::Arbitrary<uint32_t>(),
                                  fuzztest::VectorOf(fuzztest::Arbitrary<uint32_t>()).WithMaxSize(8));
}

inline auto program_domain() { return fuzztest::VectorOf(line_domain()).WithMaxSize(64); }

// A cursor over random numbers that wraps to the start when exhausted.
class Choices {
public:
  explicit Choices(const std::vector<uint32_t> &values) : _values(values) {}
  uint32_t next() { return _values.empty() ? 0 : _values[_next++ % _values.size()]; }
  // Picks one entry of a non-empty list.
  template <typename T> const T &pick(const std::vector<T> &list) { return list[next() % list.size()]; }

private:
  const std::vector<uint32_t> &_values;
  std::size_t _next = 0;
};

inline const std::vector<std::string> &symbols() {
  static const std::vector<std::string> names = {"a", "b", "loop", "L1", ".L2", "_start", "main", "x1y", "sp", "add"};
  return names;
}

inline const std::vector<std::string> &strings() {
  static const std::vector<std::string> names = {
      "\"\"", "\"hi\"", "\"a\\n\\0\"", "\"\\x4\"", "\"unterminated", "\"\\\""};
  return names;
}

inline std::string separator(Choices &c) {
  static const std::vector<std::string> spaces = {"", " ", "  ", "\t"};
  return c.pick(spaces);
}

// Returns fragments that both assemblers lex, plus bytes that stress identifiers, literals, and line handling.
inline std::vector<std::string> common_fragments() {
  return {"\n",  " ",   "\t",  ";",  ":",   ",",   "(",   ")",    "+",  "-",     "*",   "<<",  ">>",   "0x",
          "0b",  "0",   "1",   "7",  "9",   "f",   ".",   "\"",   "'",  "\\",    "\\x", "\\n", "\\0",  "\\1",
          "\\()", "@",  "$",   "_a", "a",   "L",   ".L",  "x",    "\r", "\xe2\x82\xac", "\xff", std::string(1, '\0')};
}

// Returns the Pep directives written as ".NAME".
inline std::vector<std::string> pep_directives() {
  std::vector<std::string> out;
  for (const auto &entry : pep::directive_names) out.push_back("." + std::string(entry.name));
  return out;
}

inline std::vector<std::string> pep_fragments() {
  auto out = common_fragments();
  const auto directives = pep_directives();
  out.insert(out.end(), directives.begin(), directives.end());
  const std::vector<std::string> extra = {
      "LDWA", "STWA", "ADDA", "BR", "BRNE", "CALL",  "RET",  "NOTA",   "DECO",   "STRO",  "SCALL", "@DECO",
      ",i",   ",d",   ",x",   ",s", ",sx",  "main:", "msg:", "0xFFFF", "-32768", "65535"};
  out.insert(out.end(), extra.begin(), extra.end());
  return out;
}

inline std::vector<std::string> rv_fragments() {
  auto out = common_fragments();
  const std::vector<std::string> extra = {
      ".word", ".half", ".byte", ".ascii", ".string", ".skip", ".balign", ".org",    ".equ",    ".section", ".text",
      ".data", ".bss",  ".if",   ".elseif", ".else",  ".endif", ".macro", ".endm",  "add",     "addi",     "lw",
      "sw",    "beq",   "jal",   "jalr",   "lui",     "auipc",  "li",     "la",     "mv",      "ret",      "call",
      "x0",    "x31",   "x32",   "ra",     "sp",      "a0",     "t6",     "zero",   "%hi",     "%lo",      "%pcrel_hi",
      "0(x3)", "-4(sp)", "main:", "loop:",  "0xFFFFFFFF", "2147483648"};
  out.insert(out.end(), extra.begin(), extra.end());
  return out;
}
} // namespace fuzz_asm
