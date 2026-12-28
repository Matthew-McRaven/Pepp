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

#include "lower.hpp"
#include <string_view>
#include <utility>
#include "case_files.hpp"
#include "core/compile/ir_tac/verifier.hpp"

using namespace c_lower_test;

// Add a second target for an input only if its text differs there by more than the size of int and pointers.
TEST_CASE("C lowering prints the expected IL", "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  const std::pair<std::string_view, DataLayout> targets[] = {{"pep10", pep10_data_layout()},
                                                             {"rv32", rv32_data_layout()}};
  for (const auto &input : case_files::list("langs/c/lower/cases", ".c")) {
    DYNAMIC_SECTION(input) {
      bool has_expected = false;
      for (const auto &[target, layout] : targets) {
        INFO(target);
        CompileContext ctx(layout);
        tac::Module module;
        lower_source(ctx, case_files::read(input), module);
        for (const auto &fn : module.functions) CHECK(tac::verify_ssa(*fn, module).empty());
        for (const auto &data : module.data) CHECK(tac::verify(data, module).empty());
        const auto expected = case_files::expected_path(input, target, "d");
        if (!expected) continue;
        has_expected = true;
        const auto text = module_text(module);
        INFO(text);
        CHECK(case_files::regexp_diff(text, case_files::read(*expected)) == "");
      }
      CHECK(has_expected);
    }
  }
}
