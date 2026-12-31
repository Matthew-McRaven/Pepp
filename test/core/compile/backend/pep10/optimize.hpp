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

#include <catch/catch.hpp>
#include <optional>
#include <string>
#include <string_view>
#include "case_files.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/function.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "fmt/ranges.h"

// Runs the pass on one function and returns the resulting text. The volatile line is a 0-based index into the input.
inline std::string optimize(void (*pass)(pepp::tc::MachineFunction &, pepp::tc::asmb::Context &),
                            std::string_view source, std::optional<std::size_t> volatile_line = {}) {
  using namespace pepp::tc;
  asmb::Context ctx;
  DiagnosticTable diag;
  auto p = asmb_pep::Parser(ctx, support::SeekableData{source});
  p.parse(diag);
  REQUIRE(diag.count() == 0);
  if (volatile_line)
    static_cast<asmb_pep::InstructionLine *>(ctx.lines()[*volatile_line])->instruction.is_volatile = true;
  MachineFunction *function = ctx.make_function(0);
  pass(*function, ctx);
  return fmt::format("{}", fmt::join(asmb_pep::format_source(pep::pep10::dialect(), function->lines), "\n"));
}

// Runs the pass on each cases/<directory>/<name>.pep, and compares the result with <name>.expected.pep.
inline void check_cases(void (*pass)(pepp::tc::MachineFunction &, pepp::tc::asmb::Context &),
                        const std::string &directory) {
  for (const auto &input : case_files::list("compile/backend/pep10/cases/" + directory, ".pep")) {
    DYNAMIC_SECTION(input) {
      case_files::check_text(case_files::expected_path(input), optimize(pass, case_files::read(input)) + "\n");
    }
  }
}
