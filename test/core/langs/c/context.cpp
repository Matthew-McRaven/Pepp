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

#include "core/langs/c/context.hpp"
#include <catch/catch.hpp>

TEST_CASE("C CompileContext diagnostics and reset", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  SECTION("warnings promote to errors when warnings_as_errors is enabled") {
    CompileOptions opts;
    opts.warnings_as_errors = true;
    CompileContext ctx(DataLayout::rv32(), opts);

    ctx.report({}, Severity::Warning, "unused variable");
    CHECK(ctx.has_errors());
    CHECK(ctx.error_count() == 1);
    CHECK(ctx.diagnostics().begin()->second.severity == Severity::Error);
  }

  SECTION("reset clears per-run state while preserving layout, options, and virtual files") {
    CompileContext ctx(DataLayout::pep10());
    ctx.vfs().add_file("/sys/stdbool.h", "#define bool _Bool\n");
    ctx.sources().set_contents(ctx.sources().find_or_add("main.c"), "int main(void) { return 0; }");
    ctx.report({}, Severity::Error, "bad token");
    CHECK(ctx.next_counter() == 0);
    CHECK(ctx.next_counter() == 1);
    CHECK(ctx.next_anon_id() == 0);
    (void)ctx.long_arena().make<int>(42);
    (void)ctx.short_arena().make<int>(42);

    ctx.reset();

    CHECK(ctx.sources().size() == 0);
    CHECK(ctx.diagnostics().count() == 0);
    CHECK(!ctx.has_errors());
    CHECK(ctx.next_counter() == 0);
    CHECK(ctx.next_anon_id() == 0);
    CHECK(ctx.layout().byte_order == std::endian::big);
    CHECK(ctx.vfs().exists("/sys/stdbool.h"));
  }
}

TEST_CASE("C CompileContext fatal unwinds via CompileAbort", "[scope:core][scope:core.langs][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  CompileContext ctx(DataLayout::rv32());
  CHECK_THROWS_AS(ctx.fatal({}, "unterminated comment"), CompileAbort);
  CHECK(ctx.has_errors());
  REQUIRE(ctx.diagnostics().count() == 1);
  CHECK(ctx.diagnostics().begin()->second.severity == Severity::Fatal);
}
