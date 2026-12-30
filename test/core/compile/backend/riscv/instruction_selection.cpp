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
#include "core/compile/backend/riscv/instruction_selection.hpp"
#include <catch/catch.hpp>
#include "case_files.hpp"
#include "core/compile/backend/riscv/call_lowering.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/langs/tac/printer.hpp"
#include "parse_function.hpp"

TEST_CASE("RISC-V instruction selection",
          "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  tac::Module module;
  support::SourceFileTable sources;
  parse_module(case_files::read("compile/backend/riscv/cases/instruction_selection.pept"), module, sources);
  module.form = tac::TACForm::MachineSSA;
  for (const auto &fn : module.functions) {
    backend::riscv::lower_calls(*fn, module);
    backend::riscv::select_instructions(*fn);
  }
  for (const tac::VerifierError &error : tac::verify(module)) FAIL_CHECK(tac::to_string(error.code, error.argument));
  case_files::check_text("compile/backend/riscv/cases/instruction_selection.expected.pept",
                         tac::to_string(module, sources));
}
