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

#include <catch.hpp>
#include "core/resources/about/about.hpp"

TEST_CASE("Embedded about.tar.zst supplies attribution and licenses", "[scope:core][scope:core.io][kind:int][arch:*]") {
  CHECK(!pepp::about::embedded_about_tar_zst().empty());
  CHECK(!pepp::about::project_repo_url().empty());
  CHECK(!pepp::about::maintainers().empty());
  CHECK(!pepp::about::contributors().empty());
  CHECK(!pepp::about::license_full().empty());
  CHECK(!pepp::about::license_notice().empty());
  CHECK(pepp::about::read_resource(":/about/LICENSE_FULL") == pepp::about::license_full());
  CHECK(!pepp::about::read_resource(":/about/missing").has_value());

  const auto deps = pepp::about::dependencies();
  REQUIRE(!deps.empty());
  for (const auto &dep : deps) {
    CHECK(!dep.name.empty());
    CHECK(!dep.license_text.empty());
  }
}
