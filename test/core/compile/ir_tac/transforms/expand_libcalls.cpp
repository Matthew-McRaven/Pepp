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

#include "core/compile/ir_tac/transforms/expand_libcalls.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"
#include "core/langs/tac/printer.hpp"

TEST_CASE("IL libcall expansion", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;

  // Each function is declared once, and expanding again declares nothing more.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  run_case("compile/ir_tac/transforms/cases/expand_libcalls.pept", module, sources);
  CHECK(module.declarations.size() == 10);
  expand_libcalls(module);
  CHECK(module.declarations.size() == 10);

  // The count of a RISC-V shift is an i32.
  Module rv32;
  parse_module(R"(target rv32
define @f(%a: i64, %b: i32) -> i64 {
^start:
  %shift = shl %a, %b : (i64, i32) -> i64
  ret %shift
}
)",
               rv32, sources);
  expand_libcalls(rv32);
  CHECK(to_string(rv32, sources).contains("call @__ashldi3(%a, %b) : (i64, i32) -> i64"));
}
