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
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/arch/pepx/asmb/pep_dialect.hpp"
#include "fuzz-asm.hpp"

// Generates Pep lines that follow each mnemonic's operand pattern, so the parser gets past its first-token checks.
namespace fuzz_pep {
namespace detail {
using fuzz_asm::Choices;
using fuzz_asm::separator;
using fuzz_asm::strings;
using fuzz_asm::symbols;

inline const std::vector<std::string> &numbers() {
  static const std::vector<std::string> names = {
      "0",      "1",      "-1",     "255",   "256",    "32767",  "32768",  "65535",
      "65536",  "-32768", "-32769", "0x00",  "0xFF",   "0x7FFF", "0x8000", "0xFFFF",
      "0x10000", "'a'",   "'\\n'",  "'\\x41'", "'''",  "0x",     "08"};
  return names;
}

// Valid addressing modes in both cases, plus a few that no dialect accepts.
inline const std::vector<std::string> &modes() {
  static const std::vector<std::string> names = {"i", "d", "n", "s", "sf", "x", "sx", "sfx", "I", "SX", "a", "z", ""};
  return names;
}

// Returns a number, a symbol, or an expression over them, as an operand value.
inline std::string value(Choices &c) {
  switch (c.next() % 5) {
  case 0: return c.pick(symbols());
  case 1: return c.pick(numbers()) + (c.next() % 2 ? " + " : " - ") + c.pick(symbols());
  default: return c.pick(numbers());
  }
}

inline std::string operands(const pep::MnemonicDescriptor &descriptor, Choices &c) {
  using Type = pep::MnemonicDescriptor::OperandType;
  static const auto fragments = fuzz_asm::pep_fragments();
  std::string out;
  for (const auto type : descriptor.operands()) {
    std::string text = type == Type::AddressingMode ? c.pick(modes()) : value(c);
    if (c.next() % 32 == 0) text = c.pick(fragments);
    out += (out.empty() ? " " : ",") + separator(c) + text;
  }
  return out;
}

inline std::string directive_operands(Choices &c) {
  std::string out;
  for (uint32_t i = 0, count = c.next() % 4; i < count; i++) {
    const std::string text = c.next() % 4 == 0 ? c.pick(strings()) : value(c);
    out += (i ? "," : " ") + separator(c) + text;
  }
  return out;
}

// Returns the directives written as ".NAME", in a stable order, plus one no dialect accepts.
inline const std::vector<std::string> &directives() {
  static const auto list = [] {
    std::vector<std::string> out;
    for (const auto &entry : pep::directive_names) out.push_back("." + std::string(entry.name));
    out.push_back(".BOGUS");
    return out;
  }();
  return list;
}

// Returns the mnemonic entries of a dialect sorted by name, so the same random number always picks the same one.
inline std::vector<const pep::MnemonicMap::value_type *> sorted_mnemonics(const pep::Dialect &dialect) {
  std::vector<const pep::MnemonicMap::value_type *> out;
  for (const auto &entry : dialect.mnemonics) out.push_back(&entry);
  std::ranges::sort(out, [](const auto *a, const auto *b) { return a->first < b->first; });
  return out;
}
} // namespace detail

// Returns the text of one line, without a trailing newline.
inline std::string render(const fuzz_asm::Line &line, bool pep9) {
  static const auto pep9_mnemonics = detail::sorted_mnemonics(::pep::pep9::dialect());
  static const auto pep10_mnemonics = detail::sorted_mnemonics(::pep::pep10::dialect());
  const auto &mnemonics = pep9 ? pep9_mnemonics : pep10_mnemonics;
  detail::Choices choices(line.choices);
  std::string text;
  if (line.label) text += "l" + std::to_string(*line.label % 8) + ":";
  switch (line.kind % 8) {
  case 0: break;
  case 1: text += " ; comment"; break;
  case 2:
    text += " " + detail::directives()[line.which % detail::directives().size()] + detail::directive_operands(choices);
    break;
  default: {
    const auto &[name, descriptor] = *mnemonics[line.which % mnemonics.size()];
    text += " " + name + detail::operands(descriptor, choices);
    break;
  }
  }
  return text;
}

inline std::string render(const std::vector<fuzz_asm::Line> &program, bool pep9) {
  std::string text;
  for (const auto &line : program) text += render(line, pep9) + "\n";
  return text;
}
} // namespace fuzz_pep
