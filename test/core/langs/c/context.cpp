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
#include <initializer_list>
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/pp_ident.hpp"

TEST_CASE("C CompileContext diagnostics and reset", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  SECTION("warnings promote to errors when warnings_as_errors is enabled") {
    CompileOptions opts;
    opts.warnings_as_errors = true;
    CompileContext ctx(rv32_data_layout(), opts);

    ctx.report({}, Severity::Warning, "unused variable");
    CHECK(ctx.has_errors());
    CHECK(ctx.error_count() == 1);
    CHECK(ctx.diagnostics().begin()->second.severity == Severity::Error);
  }

  SECTION("reset clears per-run state while preserving layout, options, and virtual files") {
    CompileContext ctx(pep10_data_layout());
    ctx.vfs().add_file("/sys/stdbool.h", "#define bool _Bool\n");
    ctx.sources().set_contents(ctx.sources().find_or_add("main.c"), "int main(void) { return 0; }");
    CHECK(ctx.idents().intern("user_name"));
    ctx.report({}, Severity::Error, "bad token");
    CHECK(ctx.next_counter() == 0);
    CHECK(ctx.next_counter() == 1);
    (void)ctx.long_arena().make<int>(42);
    (void)ctx.short_arena().make<int>(42);

    ctx.reset();

    CHECK(ctx.sources().size() == 0);
    CHECK(!ctx.idents().find("user_name"));
    for (const auto &entry : pp_idents) {
      CAPTURE(entry.text);
      CHECK(ctx.idents().find(entry.text) == id_of(entry.ident));
    }
    CHECK(ctx.keywords().classify(ctx.idents().find("int"), ctx.options()) == Keyword::Int);
    CHECK(ctx.diagnostics().count() == 0);
    CHECK(!ctx.has_errors());
    CHECK(ctx.next_counter() == 0);
    CHECK(ctx.layout().byte_order == bits::Order::BigEndian);
    CHECK(ctx.vfs().exists("/sys/stdbool.h"));
  }
}

TEST_CASE("C context pre-interns preprocessor names and keywords", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  CompileContext ctx(rv32_data_layout());
  const CompileOptions options;
  const auto defined_id = ctx.idents().find("defined");
  CHECK(defined_id);
  CHECK(defined_id == id_of(PPIdent::Defined));
  CHECK(ctx.idents().text(defined_id) == "defined");
  const auto missing_id = ctx.idents().find("not_interned");
  CHECK(!missing_id);
  CHECK(ctx.idents().text(missing_id).empty());
  CHECK(!ctx.keywords().classify(missing_id, options));
  CHECK(ctx.keywords().classify(ctx.idents().find("_Alignas"), options) == Keyword::Alignas);

  const auto else_id = ctx.idents().intern("else");
  CHECK(else_id == id_of(PPIdent::Else));
  CHECK(ctx.keywords().classify(else_id, options) == Keyword::Else);
  CHECK(ctx.keywords().classify(ctx.idents().intern("int"), options) == Keyword::Int);
  for (const auto ident : {PPIdent::Include, PPIdent::Once})
    CHECK_FALSE(ctx.keywords().classify(id_of(ident), options));
  CHECK(!ctx.keywords().classify(ctx.idents().intern("not_a_keyword"), options));
  // Compare both keyword lookups in C89 and C23.
  CompileOptions c89;
  c89.std = CStd::C89;
  for (const char *text : {"constexpr", "__asm__", "typeof", "inline", "while"}) {
    const auto id = ctx.idents().intern(text);
    for (const auto &opts : {options, c89})
      CHECK(ctx.keywords().classify(id, opts) == classify_keyword(text, opts));
  }
}
