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
#include <gtest/gtest.h>
#include <cstddef>
#include <string>
#include "core/compile/source/seekable.hpp"
#include <vector>

namespace fuzz_asm {
// Concatenates fragments with no separator, so neighbors can merge into multi-character tokens.
inline std::string join(const std::vector<std::string> &fragments) {
  std::string text;
  for (const auto &fragment : fragments) text += fragment;
  return text;
}

// Must reach Eof within two tokens per input byte, plus four for the boundary tokens.
template <typename Lexer> void lexes_to_eof(const std::string &text) {
  Lexer lexer(pepp::tc::support::SeekableData{text});
  const auto max_tokens = 2 * text.size() + 4;
  for (std::size_t count = 0; count < max_tokens; count++) {
    auto *tok = lexer.next_token();
    ASSERT_NE(tok, nullptr);
    if (tok->is_eof()) return;
    lexer.release_tokens();
  }
  FAIL() << "No Eof after " << max_tokens << " tokens";
}

// Returns fragments that both assemblers lex, plus bytes that stress identifiers, literals, and line handling.
inline std::vector<std::string> common_fragments() {
  return {"\n",  " ",   "\t",  ";",  ":",   ",",   "(",   ")",    "+",  "-",     "*",   "<<",  ">>",   "0x",
          "0b",  "0",   "1",   "7",  "9",   "f",   ".",   "\"",   "'",  "\\",    "\\x", "\\n", "\\0",  "\\1",
          "\\()", "@",  "$",   "_a", "a",   "L",   ".L",  "x",    "\r", "\xe2\x82\xac", "\xff", std::string(1, '\0')};
}

inline std::vector<std::string> pep_fragments() {
  auto out = common_fragments();
  const std::vector<std::string> extra = {
      ".ASCII", ".BLOCK", ".BYTE",  ".WORD",   ".ORG",    ".BURN",   ".EQUATE", ".EXPORT", ".IMPORT", ".SECTION",
      ".ALIGN", ".INPUT", ".OUTPUT", ".MACRO", ".MACROEND", ".IF",   ".ELSE",   ".ENDIF",  "LDWA",    "STWA",
      "ADDA",   "BR",     "BRNE",   "CALL",    "RET",     "NOTA",    "DECO",    "STRO",    "SCALL",   "@DECO",
      ",i",     ",d",     ",x",     ",s",      ",sx",     "main:",   "msg:",    "0xFFFF",  "-32768",  "65535"};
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
