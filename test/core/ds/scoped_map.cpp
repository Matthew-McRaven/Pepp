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

#include "core/ds/scoped_map.hpp"
#include <catch/catch.hpp>
#include <stdexcept>

TEST_CASE("Scoped map restores shadowed entries when the inner scope is popped",
          "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  using Key = pepp::bts::OpaqueHandle<struct ScopedMapTestTag>;
  constexpr Key shadowed{1}, outer_only{2};
  pepp::bts::ScopedMap<Key, int> map;
  CHECK_THROWS_AS(map.pop_scope(), std::logic_error);
  CHECK_THROWS_AS(map.define(shadowed, 1), std::logic_error);
  CHECK_FALSE(map.lookup(shadowed));
  CHECK_FALSE(map.lookup_innermost(shadowed));

  map.push_scope();
  map.define(shadowed, 1);
  map.define(shadowed, 2);
  map.define(outer_only, 3);
  CHECK(*map.lookup(shadowed) == 2);

  map.push_scope();
  CHECK_FALSE(map.lookup_innermost(shadowed));
  map.define(shadowed, 4);
  CHECK(*map.lookup_innermost(shadowed) == 4);
  CHECK(*map.lookup(shadowed) == 4);
  CHECK(*map.lookup(outer_only) == 3);
  CHECK(map.innermost_entries().size() == 1);
  CHECK(map.depth() == 2);

  map.pop_scope();
  CHECK(*map.lookup(shadowed) == 2);
}
