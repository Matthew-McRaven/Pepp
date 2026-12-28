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

#include "./parser.hpp"
#include <catch/catch.hpp>
#include <cstring>
#include <string_view>
#include <utility>
#include "case_files.hpp"
#include "core/langs/c/ast/printer.hpp"

using namespace c_parser_test;

// Add a second target for an input only if its tree differs there.
TEST_CASE("C parser builds the recorded syntax trees",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  const std::pair<std::string_view, pepp::tc::DataLayout> targets[] = {{"pep10", pep10_data_layout()},
                                                                       {"rv32", rv32_data_layout()}};
  for (const auto &input : case_files::list("langs/c/parse/cases", ".c")) {
    DYNAMIC_SECTION(input) {
      bool has_expected = false;
      for (const auto &[target, layout] : targets) {
        const auto expected = case_files::expected_path(input, target, "ast");
        if (!expected) continue;
        has_expected = true;
        CompileContext ctx(layout);
        const auto unit = parse_source(ctx, case_files::read(input));
        REQUIRE_FALSE(ctx.has_errors());
        // A reset arena reuses its first chunk, so overwrite that chunk to expose any dangling view.
        ctx.reset_short();
        for (int i = 0; i < 16; ++i) std::memset(ctx.short_arena().allocate(512, 8), 0xAA, 512);
        case_files::check_text(*expected, to_string(unit, ctx));
      }
      CHECK(has_expected);
    }
  }
}
