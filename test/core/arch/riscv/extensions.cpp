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

#include <catch/catch.hpp>
#include <string_view>
#include <utility>
#include "core/arch/riscv/isa/rv_extensions.hpp"

TEST_CASE("RISC-V ISA strings", "[scope:core][scope:core.arch][kind:unit][arch:rv]") {
  for (const std::string_view text : {"rv32i", "rv32i2p1", "rv32i_"}) {
    CAPTURE(text);
    CHECK(riscv::parse_isa_string(text) == riscv::Extensions::I);
  }

  // riscv64-elf-gcc 15.2 prints these messages.
  const std::pair<std::string_view, std::string_view> errors[] = {
      {"", "ISA string must begin with rv32 or rv64"},
      {"rv32", "first ISA subset must be 'e', 'i' or 'g'"},
      {"rv32mi", "first ISA subset must be 'e', 'i' or 'g'"},
      {"rv32i_i", "i, e or g must be the first extension"},
      {"rv32izfoo", "extension 'zfoo' starts with 'z' but is unsupported standard extension"},
      {"rv32isfoo", "extension 'sfoo' starts with 's' but is unsupported standard supervisor extension"},
      {"rv32ixfoo", "extension 'xfoo' starts with 'x' but is unsupported non-standard extension"},
      // GCC accepts the strings below.
      {"rv64i", "ABI requires '-march=rv32'"},
      {"rv32im", "extension 'm' is unsupported standard single letter extension"},
      {"rv32i3p0", "unsupported version number 3.0 for extension 'i'"},
  };
  for (const auto &[text, message] : errors) {
    CAPTURE(text);
    const auto extensions = riscv::parse_isa_string(text);
    REQUIRE_FALSE(extensions.has_value());
    CHECK(riscv::to_string(extensions.error()) == message);
  }
}
