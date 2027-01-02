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
  ASCIZ,
  ATTRIBUTE,
  BALIGN,
  BSS,
  BYTE,
  COMM,
  DATA,
  EQUATE,
  GLOBAL,
  HALF,
  HIDDEN,
  IDENT,
  LOCAL,
  OPTION,
  P2ALIGN,
  RODATA,
  SECTION,
  TEXT,
  TYPE,
  USER_ERROR,
  WEAK,
  WORD,
};

// asmb::Parser parses the directives shared with the other targets (e.g., .ascii).
// As in GNU as for RISC-V, .align takes a power of two.
inline constexpr auto directive_names = std::to_array<std::pair<std::string_view, Directive>>({
    {"ASCIZ", Directive::ASCIZ},     {"ATTRIBUTE", Directive::ATTRIBUTE}, {"BALIGN", Directive::BALIGN},
    {"BSS", Directive::BSS},         {"BYTE", Directive::BYTE},           {"COMM", Directive::COMM},
    {"DATA", Directive::DATA},       {"EQUATE", Directive::EQUATE},       {"ERROR", Directive::USER_ERROR},
    {"GLOBAL", Directive::GLOBAL},   {"HALF", Directive::HALF},           {"HIDDEN", Directive::HIDDEN},
    {"IDENT", Directive::IDENT},     {"LOCAL", Directive::LOCAL},         {"OPTION", Directive::OPTION},
    {"P2ALIGN", Directive::P2ALIGN}, {"RODATA", Directive::RODATA},       {"SECTION", Directive::SECTION},
    {"TEXT", Directive::TEXT},       {"TYPE", Directive::TYPE},           {"WEAK", Directive::WEAK},
    {"WORD", Directive::WORD},       {"ALIGN", Directive::P2ALIGN},       {"EQU", Directive::EQUATE},
    {"GLOBL", Directive::GLOBAL},    {"SET", Directive::EQUATE},          {"STRING", Directive::ASCIZ},
});

// Returns nullopt for an unknown name. Callers must pass it in upper case.
constexpr std::optional<Directive> parse_directive(std::string_view name) {
  const auto it = std::ranges::find(directive_names, name, &std::pair<std::string_view, Directive>::first);
  return it == directive_names.end() ? std::nullopt : std::optional(it->second);
}
} // namespace riscv
