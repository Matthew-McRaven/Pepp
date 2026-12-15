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
#include "core/compile/ssa/ref.hpp"

TEST_CASE("IL references", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  CHECK(!Ref{});
  CHECK(undef);
  CHECK(Ref{RefKind::Tmp, 1} != Ref{RefKind::Con, 1});
  CHECK(Ref::integer(-3).kind == RefKind::Int);
  CHECK(Ref::integer(-3).int_value() == -3);
  CHECK(Ref::tmp(TmpID{3}).tmp_id() == TmpID{3});
  CHECK(Ref::con(ConID{5}).con_id() == ConID{5});
  CHECK(Ref::con(ConID{}) == undef);
}
