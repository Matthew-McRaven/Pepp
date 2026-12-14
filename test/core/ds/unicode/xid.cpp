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
#include "core/ds/unicode/xid.hpp"

TEST_CASE("Identifier code point classification", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;

  CHECK(is_xid_start(U'a'));
  CHECK(is_xid_start(U'Z'));
  CHECK(is_xid_start(U'\u03B1'));
  CHECK(!is_xid_start(U'\u221E'));
  CHECK(!is_xid_start(U'\u00B2'));
  CHECK(!is_xid_start(U'\u0301'));
  CHECK(!is_xid_start(U'0'));
  CHECK(!is_xid_start(U'_'));
  CHECK(!is_xid_start(U' '));

  CHECK(is_xid_continue(U'a'));
  CHECK(is_xid_continue(U'\u03B1'));
  CHECK(is_xid_continue(U'0'));
  CHECK(is_xid_continue(U'_'));
  CHECK(!is_xid_continue(U'\u221E'));
  CHECK(!is_xid_continue(U'\u00B2'));
  CHECK(is_xid_continue(U'\u0301'));
  CHECK(!is_xid_continue(U'+'));
  CHECK(!is_xid_continue(U' '));
}
