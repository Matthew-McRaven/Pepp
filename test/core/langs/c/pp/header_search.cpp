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
#include "core/io/in_memory_filesystem_provider.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/header_search.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C header search uses the includer and the directory that supplied it",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  CompileOptions opts;
  opts.include_dirs = {{"/quote", true}, {"/sys"}, {"/next"}};
  CompileContext ctx(rv32_data_layout(), opts);
  const auto includer = ctx.sources().find_or_add("/proj/main.c");
  for (const std::string_view path :
       {"/proj/local.h", "/quote/local.h", "/quote/both.h", "/sys/both.h", "/next/both.h", "/quote/only.h"})
    ctx.vfs().add_file(path, std::string(path));
  ctx.vfs().add_file("/proj/d/x.h", "absolute");

  SECTION("quoted names preserve backslashes and advance only on success") {
    auto tokens = lex_text(ctx, R"src(<bad "/proj/d\x.h" tail)src", ctx.short_arena());
    SpanCursor cursor(tokens, {});
    CHECK_FALSE(read_header_name(cursor));
    CHECK(cursor.peek().is_punct(Punct::LAngle));
    cursor.skip(2);
    const auto header = read_header_name(cursor);
    REQUIRE(header);
    CHECK_FALSE(header->is_angled);
    CHECK(header->path == R"(/proj/d\x.h)");
    CHECK(cursor.peek().text == "tail");
    const auto result = resolve_header(ctx, *header, false, includer, true, {});
    REQUIRE(result);
    CHECK(result->path == "/proj/d/x.h");
    CHECK_FALSE(result->search_index);
    CHECK(*result->contents == "absolute");
  }

  SECTION("quote-only directories apply to quoted search") {
    const auto check = [&](const HeaderName &header, bool is_next, bool main, std::optional<std::size_t> start,
                           std::string_view path, std::optional<std::size_t> index) {
      CAPTURE(header.path, header.is_angled, is_next);
      const auto result = resolve_header(ctx, header, is_next, includer, main, start);
      REQUIRE(result);
      CHECK(result->path == path);
      CHECK(result->search_index == index);
      CHECK(*result->contents == path);
    };
    check({"local.h", false}, true, true, {}, "/proj/local.h", {});
    check({"both.h", false}, false, true, {}, "/quote/both.h", 0);
    check({"both.h", true}, false, true, {}, "/sys/both.h", 1);
    check({"both.h", true}, true, false, 1, "/next/both.h", 2);
    CHECK_FALSE(resolve_header(ctx, {"only.h", true}, false, includer, true, {}));
  }
}
