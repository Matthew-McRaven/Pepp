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

#include "core/compile/backend/pep10/calling_convention.hpp"
#include <array>
#include <catch/catch.hpp>
#include "core/langs/ssa/parser.hpp"

TEST_CASE("Pep/10 argument locations", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  using namespace pepp::tc;
  using backend::pep10::ArgumentLocation, backend::pep10::ArgumentLocations;

  ssa::Module module;
  support::SourceFileTable sources;
  DiagnosticTable diag;
  ssa::parse(diag, module, sources, R"(!trio = { i8, i8, i8 }
declare @scalars(i16, s8, i32, i16) -> i16
declare @wide_first(i32, i16) -> i16
declare @record(i16 {byval = !trio}, i16) -> !trio
declare @variadic(i16, ...)
declare @result_in_registers(i16) -> i32
declare @result_in_memory(i16, i64) -> i64
)");
  REQUIRE(diag.count() == 0);

  const ArgumentLocation in_a{backend::pep10::register_a};
  const auto on_stack = [](u32 offset) { return ArgumentLocation{{}, offset}; };
  // The hidden result pointer takes offset 0 in @record and @result_in_memory. The 3-byte !trio argument of @record
  // fills two words.
  const std::array<ArgumentLocations, 6> expected{{
      {{in_a, on_stack(0), on_stack(2), on_stack(6)}, 8},
      {{on_stack(0), on_stack(4)}, 6},
      {{on_stack(2), on_stack(6)}, 8},
      {{on_stack(0)}, 2},
      {{in_a}, 0},
      {{in_a, on_stack(2)}, 10},
  }};
  REQUIRE(module.declarations.size() == expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i) {
    const ArgumentLocations found = backend::pep10::locate_arguments(module.declarations[i].signature, module);
    CHECK(found.arguments == expected[i].arguments);
    CHECK(found.stack_bytes == expected[i].stack_bytes);
  }
}
