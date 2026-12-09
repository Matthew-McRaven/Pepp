/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/ds/linenumbers.hpp"
#include "core/integers.h"

namespace pep::ucode {
// A condition on one or two bytes of memory (e.g., Mem[0x00FF]=0xAB).
struct MemoryTest {
  u16 address = 0;
  // Big-endian when size is 2.
  u16 value = 0;
  u8 size = 1;
};

// A condition on a register of the datapath's bank (e.g., IR=0xAB0000).
struct RegisterTest {
  // Non-owning pointer to the register-under-test.
  const uarch::BankRegister *reg = nullptr;
  u32 value = 0;
};

// A condition on a status bit (e.g., S=1).
struct StatusTest {
  // Indexes into a Description::status_bits.
  u8 bit = 0;
  bool value = false;
};

using Test = std::variant<MemoryTest, RegisterTest, StatusTest>;

// One line of microcode source.
struct Line {
  enum class Type { Code, Pre, Post };
  Type type = Type::Code;
  uarch::ControlWord controls;
  // 0-based cycle number. Empty if the line asserts no signal.
  std::optional<u16> address = std::nullopt;
  // Includes the leading //.
  std::optional<std::string> comment = std::nullopt;
  // Empty unless type is Pre or Post.
  std::vector<Test> tests;
};

struct Error {
  // 0-based.
  u32 line = 0;
  std::string message;
};

// The result of parsing one source file.
struct Program {
  std::vector<Line> lines;
  std::vector<Error> errors;
};

// The tests of UnitPre and UnitPost lines, in source order.
struct Tests {
  std::vector<Test> pre, post;
};

// Returns true if line asserts at least one signal.
bool is_code_line(const Line &line);
// The control words of the code lines, in source order.
std::vector<uarch::ControlWord> microcode(const Program &program);
Tests collect_tests(const Program &program);
// Map each code line's 0-based source line to its address.
pepp::Line2Address addresses(const Program &program);
} // namespace pep::ucode
