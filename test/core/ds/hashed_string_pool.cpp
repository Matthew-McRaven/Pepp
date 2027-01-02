/*
 * Copyright (c) 2024-2026 J. Stanley Warford, Matthew McRaven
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
#include <stdexcept>
#include "core/ds/hashed_string_pool.hpp"

TEST_CASE("HashedStringPool rejects access after its arena resets",
          "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  pepp::bts::ObjectArena arena;
  pepp::bts::HashedStringPool strings(arena);
  const auto id = strings.intern("first");
  arena.reset();

  CHECK_THROWS_AS(strings.find("first"), std::logic_error);
  CHECK_THROWS_AS(strings.text(id), std::logic_error);

  strings.reset();
  CHECK_FALSE(strings.find("first"));
  CHECK(strings.text(strings.intern("second")) == "second");
}
