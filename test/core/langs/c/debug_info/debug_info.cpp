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

#include "core/langs/c/debug_info/debug_info.hpp"
#include <catch/catch.hpp>
#include "../../../support/case_files.hpp"
#include "../parse/parser.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "debug_info.hpp"

using namespace c_debug_info_test;
using namespace c_parser_test;

TEST_CASE("C functions and objects become DWARF entries",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  for (const auto &input : case_files::list("langs/c/debug_info/cases", ".c")) {
    const auto expected = case_files::expected_path(input, "pep10", "dwarf");
    if (!expected) continue;
    CAPTURE(input);
    CompileContext ctx(pep10_data_layout());
    tac::Module module;
    DebugInfo debug_info(ctx);
    lower_to_tac(ctx, parse_source(ctx, case_files::read(input)), module, &debug_info);
    REQUIRE_FALSE(ctx.has_errors());
    const auto &tree = debug_info.tree();
    case_files::check_text(*expected, children_text(tree, tree.root()));
  }
}
