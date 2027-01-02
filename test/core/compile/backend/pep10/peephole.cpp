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
#include "core/compile/backend/pep10/peephole.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "optimize.hpp"

using pepp::tc::backend::pep10::run_peephole;

TEST_CASE("Pep/10 peephole prints the recorded text",
          "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:pep10]") {
  check_cases(run_peephole, "peephole");
}

TEST_CASE("Pep/10 peephole keeps a pair with a volatile stack adjustment",
          "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:pep10]") {
  const std::string_view source = R"(         SUBSP   2,i
         SUBSP   4,i)";
  CHECK(optimize(run_peephole, source, 1) == source);
}
