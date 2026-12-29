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
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/c/lex/spliced_source.hpp"

TEST_CASE("C spliced source maps physical intervals",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using pepp::tc::c::SplicedSource;
  using pepp::tc::support::Location;
  pepp::bts::ObjectArena arena;

  SECTION("consecutive splices share an offset") {
    const SplicedSource source("x\\\n\\\r\n+y", arena);
    CHECK(source.text() == "x+y\n");
    CHECK(source.interval(0, 1).upper() == Location(0, 1));
    CHECK(source.interval(1, 2).lower() == Location(2, 0));
    const auto empty = source.interval(1, 1);
    CHECK(empty.lower() == Location(2, 0));
    CHECK(empty.upper() == empty.lower());
    const auto eof = source.interval(4, 4);
    CHECK(eof.lower() == Location(3, 0));
    CHECK(eof.upper() == eof.lower());
  }

  SECTION("a token spans a splice") {
    const SplicedSource source("\\\nab\\\nc\n", arena);
    CHECK(source.text() == "abc\n");
    const auto token = source.interval(0, 3);
    CHECK(token.lower() == Location(1, 0));
    CHECK(token.upper() == Location(2, 1));
  }

  SECTION("empty input gains a newline") {
    const SplicedSource source("", arena);
    CHECK(source.text() == "\n");
    CHECK(source.interval(0, 0).lower() == Location(0, 0));
    CHECK(source.interval(1, 1).lower() == Location(1, 0));
  }

  SECTION("a lone carriage return starts a row") {
    const SplicedSource source("x\ry", arena);
    CHECK(source.text() == "x\ny\n");
    CHECK(source.interval(2, 3).lower() == Location(1, 0));
  }

  SECTION("a byte-order mark occupies three columns") {
    const SplicedSource source("\xEF\xBB\xBF" "x\n", arena);
    CHECK(source.text() == "   x\n");
    CHECK(source.interval(3, 4).lower() == Location(0, 3));
  }

  SECTION("borrows a text that needs no change") {
    constexpr std::string_view text = "a\\b\nc\n";
    const auto source = SplicedSource::borrow(text, arena);
    CHECK(static_cast<const void *>(source.text().data()) == text.data());
    const SplicedSource copy(text, arena);
    for (std::size_t i = 0; i <= text.size(); ++i) CHECK(source.interval(i, i).lower() == copy.interval(i, i).lower());
    for (const std::string_view changed : {"x", "x\\\ny\n", "x\r\n", "\xEF\xBB\xBFx\n"}) {
      CAPTURE(changed);
      CHECK(SplicedSource::borrow(changed, arena).text() == SplicedSource(changed, arena).text());
    }
  }

  SECTION("a final splice preserves the row before the supplied newline") {
    const SplicedSource source("x\\\n", arena);
    CHECK(source.text() == "x\n");
    CHECK(source.interval(0, 1).upper() == Location(0, 1));
    CHECK(source.interval(1, 2).lower() == Location(1, 0));
    CHECK(source.interval(2, 2).lower() == Location(2, 0));
  }
}
