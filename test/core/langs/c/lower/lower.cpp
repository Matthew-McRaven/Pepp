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

#include "core/langs/c/lower/lower.hpp"
#include <array>
#include <catch/catch.hpp>
#include <string>
#include "../parse/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "fmt/format.h"

using namespace c_parser_test;

TEST_CASE("C lowering returns an unfolded sum and survives a context reset",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view name;
    std::string_view int_class;
  };
  for (const auto &[layout, name, int_class] : {Target{pep10(), "pep10", "i16"}, Target{rv32(), "rv32", "i32"}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_to_ssa(ctx, parse_source(ctx, "int main(void) { return 2 + 3; }"), module);
    REQUIRE_FALSE(ctx.has_errors());
    ctx.reset();
    const support::SourceFileTable sources;
    const auto expected = fmt::format(
        "target {0}\n\ndefine @main() -> {1} {{\n^bb0:\n  %0 = add 2, 3 : ({1}, {1}) -> {1}\n  ret %0\n}}\n", name,
        int_class);
    CHECK(ssa::to_string(module, sources) == expected);

    ssa::Module skipped;
    lower_to_ssa(ctx, parse_source(ctx, "int main(void) { return 2 * 3; }"), skipped);
    const std::array<std::string, 1> messages{"sorry, unimplemented: lowering this expression"};
    check_messages(ctx, messages);
    CHECK(skipped.functions.empty());
  }
}
