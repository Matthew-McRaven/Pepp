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

#include <algorithm>
#include <catch.hpp>
#include "core/resources/crt/crt.hpp"

TEST_CASE("Embedded crt.tar.zst supplies the C runtime's source", "[scope:core][scope:core.io][kind:int][arch:*]") {
  const auto &sources = pepp::crt::sources();
  const auto files = sources.enumerate_files("compiler-rt");
  CHECK(std::ranges::contains(files, "compiler-rt/int_lib.h"));
  CHECK(std::ranges::contains(files, "compiler-rt/mulhi3.c"));
  const auto source = sources.read_file("compiler-rt/mulhi3.c");
  REQUIRE(source != nullptr);
  CHECK(source->contains("__mulhi3"));
}
