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
#include <fuzztest/fuzztest.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <vector>
#include "core/arch/riscv/asmb/rv_mnemonics.hpp"
#include "fuzz-asm.hpp"

// Generates RISC-V lines that follow each mnemonic's operand pattern, so the parser gets past its first-token checks.
namespace fuzz_rv {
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

namespace detail {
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

inline const std::vector<std::string> &registers() {
  static const std::vector<std::string> names = {
      "x0",  "x1",  "x2",  "x3",  "x5",  "x8",  "x10", "x15", "x17", "x31", "x32", "zero", "ra", "sp", "gp", "tp",
      "t0",  "t6",  "s0",  "fp",  "s11", "a0",  "a7",  "A0",  "SP",  "r0",  "x",   "x-1"};
  return names;
}

inline const std::vector<std::string> &symbols() {
  static const std::vector<std::string> names = {"a", "b", "loop", "L1", ".L2", "_start", "main", "x1y", "sp", "add"};
  return names;
}

inline const std::vector<std::string> &numbers() {
  static const std::vector<std::string> names = {
      "0",     "1",         "-1",         "4",         "2047",      "2048",       "-2048",      "-2049", "4095",
      "4096",  "0x7ff",     "0x800",      "0xFFF",     "0xFFFFF",   "0x100000",   "0x7FFFFFFF", "0xFFFFFFFF",
      "0b101", "2147483648", "4294967296", "-2147483648", "'a'",    "'\\n'",      "'\\x41'",    "1_0",  "0x"};
  return names;
}

inline const std::vector<std::string> &fences() {
  static const std::vector<std::string> names = {"iorw", "rw", "r", "w", "i", "o", "ir", "ow", "0", "wr", "x"};
  return names;
}

inline const std::vector<std::string> &directives() {
  static const std::vector<std::string> names = {
      ".word",   ".half",  ".byte",  ".ascii", ".asciz", ".string", ".block", ".skip",    ".zero",  ".balign",
      ".p2align", ".align", ".org",  ".equ",   ".equate", ".set",   ".section", ".text", ".data",  ".bss",
      ".rodata", ".global", ".globl", ".local", ".weak",  ".hidden", ".if",   ".elseif", ".else",  ".endif",
      ".macro",  ".endm",  ".error", ".bogus"};
  return names;
}

inline const std::vector<std::string> &strings() {
  static const std::vector<std::string> names = {
      "\"\"", "\"hi\"", "\"a\\n\\0\"", "\"\\x4\"", "\"unterminated", "\"\\\""};
  return names;
}

// Returns a number, a symbol, or an expression over them, as an immediate operand.
inline std::string immediate(Choices &c) {
  switch (c.next() % 5) {
  case 0: return c.pick(symbols());
  case 1: return c.pick(numbers()) + (c.next() % 2 ? " + " : " - ") + c.pick(symbols());
  case 2: return "(" + c.pick(numbers()) + ")";
  default: return c.pick(numbers());
  }
}

inline std::string separator(Choices &c) {
  static const std::vector<std::string> spaces = {"", " ", "  ", "\t"};
  return c.pick(spaces);
}

// Writes the operands listed by the descriptor, replacing an operand with a stray fragment one time in 32.
inline std::string operands(const riscv::MnemonicDescriptor &descriptor, Choices &c) {
  using Type = riscv::Operand::Type;
  static const auto fragments = fuzz_asm::rv_fragments();
  std::string out;
  const auto operand_list = descriptor.operands();
  for (std::size_t i = 0; i < operand_list.size(); i++) {
    std::string text;
    switch (operand_list[i].type) {
    case Type::Register: text = c.pick(registers()); break;
    case Type::ParenthesizedRegister: text = "(" + c.pick(registers()) + ")"; break;
    case Type::Fence: text = c.pick(fences()); break;
    default: text = immediate(c); break;
    }
    if (c.next() % 32 == 0) text = c.pick(fragments);
    out += separator(c) + text;
    if (descriptor.comma_after(i) && i + 1 < operand_list.size()) out += ",";
  }
  return out;
}

inline std::string directive_operands(Choices &c) {
  std::string out;
  for (uint32_t i = 0, count = c.next() % 4; i < count; i++) {
    const std::string text = c.next() % 4 == 0 ? c.pick(strings()) : immediate(c);
    out += (i ? "," : "") + separator(c) + text;
  }
  return out;
}
} // namespace detail

// Returns the mnemonics known to the assembler, in a stable order.
inline const std::vector<const riscv::Mnemonic *> &mnemonics() {
  static const auto list = [] {
    std::vector<const riscv::Mnemonic *> out;
    for (const auto &entry : riscv::string_to_mnemonic) out.push_back(&entry);
    return out;
  }();
  return list;
}

// Returns the text of one line, without a trailing newline.
inline std::string render(const Line &line) {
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
    const auto &entry = *mnemonics()[line.which % mnemonics().size()];
    text += " " + entry.name + detail::operands(entry.mn, choices);
    break;
  }
  }
  return text;
}

inline std::string render(const std::vector<Line> &program) {
  std::string text;
  for (const auto &line : program) text += render(line) + "\n";
  return text;
}
} // namespace fuzz_rv
