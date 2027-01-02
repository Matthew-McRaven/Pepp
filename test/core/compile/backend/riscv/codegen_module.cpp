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
#include "core/compile/backend/riscv/codegen_module.hpp"
#include <catch/catch.hpp>
#include <fmt/ranges.h>
#include <memory>
#include "case_files.hpp"
#include "core/driver/asmb_driver.hpp"
#include "parse_function.hpp"

TEST_CASE("RISC-V code generation", "[scope:core][scope:core.compile][scope:core.compile.backend][kind:int][arch:rv]") {
  using namespace pepp::tc;
  tac::Module module;
  support::SourceFileTable sources;
  parse_module(case_files::read("compile/backend/riscv/cases/codegen_module.pept"), module, sources);
  auto context = std::make_unique<asmb::Context>();
  asmb::Streamer<asmb_riscv::Instruction> streamer{*context};
  DiagnosticTable diagnostics;
  backend::riscv::codegen_module(diagnostics, module, streamer);
  CHECK(diagnostics.count() == 0);
  const DriverResult result = assemble_riscv({}, riscv::Extensions::I, {.source = true}, std::move(context));
  CHECK(result.ok());
  case_files::check_text("compile/backend/riscv/cases/codegen_module.expected.s",
                         fmt::format("{}\n", fmt::join(result.formatted_source.value(), "\n")));
}
