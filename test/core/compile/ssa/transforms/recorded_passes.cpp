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
#include <string>
#include "../../../support/case_files.hpp"
#include "../run_pass.hpp"
#include "core/langs/ssa/printer.hpp"

// `il --passes=<pass> <name>.ssa` prints <name>.expected.ssa.
TEST_CASE("IL passes print the recorded text", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  for (const auto &input : case_files::list("compile/ssa/transforms/cases", ".ssa")) {
    DYNAMIC_SECTION(input) {
      pepp::tc::ssa::Module module;
      pepp::tc::support::SourceFileTable sources;
      run_case(input, module, sources);
      case_files::check_text(case_files::expected_path(input), to_string(module, sources));
    }
  }
}
