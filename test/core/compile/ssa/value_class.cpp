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
#include "core/compile/ir_ssa/value_class.hpp"

TEST_CASE("IL value classes on IP16L32 and ILP32", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::ssa;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();

  CHECK(is_integer(ValueClass::I64));
  CHECK(is_floating(ValueClass::F32));

  CHECK(pointer_class(pep) == ValueClass::I16);
  CHECK(pointer_class(rv) == ValueClass::I32);
  CHECK(integer_class(pep, IntKind::Int) == ValueClass::I16);
  CHECK(integer_class(rv, IntKind::Int) == ValueClass::I32);
  CHECK(integer_class(rv, IntKind::LLong) == ValueClass::I64);
  CHECK(integer_class(rv, IntKind::SChar) == std::nullopt);
}
