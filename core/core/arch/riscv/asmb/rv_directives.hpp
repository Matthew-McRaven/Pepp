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
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>
#include "core/integers.h"

namespace riscv {
enum class Directive : u8 {
  ASCII,
  ASCIZ,
  BALIGN,
  BLOCK,
  BSS,
  BYTE,
  DATA,
  ELSE,
  ELSEIF,
  ENDIF,
  ENDM,
  EQUATE,
  FILE,
  GLOBAL,
  HALF,
  HIDDEN,
  IF,
  LOC,
  LOCAL,
  MACRO,
  ORG,
  P2ALIGN,
  RODATA,
  SECTION,
  SIZE,
  TEXT,
  USER_ERROR,
  WEAK,
  WORD,
};

inline constexpr auto directive_names = std::to_array<std::pair<std::string_view, Directive>>({
    {"ASCII", Directive::ASCII},
    {"ASCIZ", Directive::ASCIZ},
    {"BALIGN", Directive::BALIGN},
    {"BLOCK", Directive::BLOCK},
    {"BSS", Directive::BSS},
    {"BYTE", Directive::BYTE},
    {"DATA", Directive::DATA},
    {"ELSE", Directive::ELSE},
    {"ELSEIF", Directive::ELSEIF},
    {"ENDIF", Directive::ENDIF},
    {"ENDM", Directive::ENDM},
    {"EQUATE", Directive::EQUATE},
    {"ERROR", Directive::USER_ERROR},
    {"FILE", Directive::FILE},
    {"GLOBAL", Directive::GLOBAL},
    {"HALF", Directive::HALF},
    {"HIDDEN", Directive::HIDDEN},
    {"IF", Directive::IF},
    {"LOC", Directive::LOC},
    {"LOCAL", Directive::LOCAL},
    {"MACRO", Directive::MACRO},
    {"ORG", Directive::ORG},
    {"P2ALIGN", Directive::P2ALIGN},
    {"RODATA", Directive::RODATA},
    {"SECTION", Directive::SECTION},
    {"SIZE", Directive::SIZE},
    {"TEXT", Directive::TEXT},
    {"WEAK", Directive::WEAK},
    {"WORD", Directive::WORD},
    {"ALIGN", Directive::P2ALIGN}, // GNU as for RISC-V reads .align as a power of two.
    {"EQU", Directive::EQUATE},
    {"GLOBL", Directive::GLOBAL},
    {"SET", Directive::EQUATE},
    {"SKIP", Directive::BLOCK},
    {"STRING", Directive::ASCIZ},
    {"ZERO", Directive::BLOCK},
});

// Returns nullopt for an unknown name. Callers must pass it in upper case.
constexpr std::optional<Directive> parse_directive(std::string_view name) {
  const auto it = std::ranges::find(directive_names, name, &std::pair<std::string_view, Directive>::first);
  return it == directive_names.end() ? std::nullopt : std::optional(it->second);
}
} // namespace riscv
