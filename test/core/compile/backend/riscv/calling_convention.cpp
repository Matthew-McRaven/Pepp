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
#include "core/compile/backend/riscv/calling_convention.hpp"
#include <catch/catch.hpp>
#include "core/compile/backend/riscv/registers.hpp"
#include "parse_function.hpp"

TEST_CASE("RISC-V argument locations",
          "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  using backend::riscv::ArgumentLocation, backend::riscv::ArgumentLocations, backend::riscv::WordLocation;
  using enum riscv::ABIReg;

  tac::Module module;
  support::SourceFileTable sources;
  parse_module(R"(target rv32
!small = { i8, i8, i8 }
!pair = { i32, i32 }
!aligned = { i64 }
!large = { i32, i32, i32 }
declare @split(i32, i32 {byval = !large}, i32 {byval = !small}, i32 {byval = !pair}, i64, i64, i64, i32) -> !pair
declare @indirect(i32 {byval = !aligned}, i64) -> !large
declare @unnamed(i32, i64, i64, i32 {byval = !pair}, i32 {byval = !aligned}) -> i64
)",
               module, sources);
  // The first argument is named, and the others are not.
  module.declarations[2].signature.unnamed_params = 4;

  const auto in = [](riscv::ABIReg reg) { return WordLocation{backend::riscv::register_ref(reg)}; };
  const auto at = [](u32 offset) { return WordLocation{{}, offset}; };
  // A named argument of two words may start at an odd register, or have its second word on the stack. The next one is
  // aligned to 8 bytes, which leaves a gap.
  const std::array<ArgumentLocations, 3> expected{{
      {{{false, {in(a0)}},
        {true, {in(a1)}},
        {false, {in(a2)}},
        {false, {in(a3), in(a4)}},
        {false, {in(a5), in(a6)}},
        {false, {in(a7), at(0)}},
        {false, {at(8), at(12)}},
        {false, {at(16)}}},
       {false, {in(a0), in(a1)}},
       8,
       20},
      {{{false, {in(a1), in(a2)}}, {false, {in(a3), in(a4)}}}, {true, {in(a0)}}, 5, 0},
      {{{false, {in(a0)}},
        {false, {in(a2), in(a3)}},
        {false, {in(a4), in(a5)}},
        {false, {in(a6), in(a7)}},
        {false, {at(0), at(4)}}},
       {false, {in(a0), in(a1)}},
       8,
       8},
  }};
  REQUIRE(module.declarations.size() == expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i) {
    INFO(i);
    const auto found = backend::riscv::locate_arguments(module.declarations[i].signature, module);
    CHECK(found.arguments == expected[i].arguments);
    CHECK(found.result == expected[i].result);
    CHECK(found.register_count == expected[i].register_count);
    CHECK(found.stack_bytes == expected[i].stack_bytes);
  }
}
