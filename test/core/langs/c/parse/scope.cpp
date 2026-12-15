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

#include "core/langs/c/parse/scope.hpp"
#include <catch/catch.hpp>

TEST_CASE("C nested scopes shadow outer declarations until popped",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  constexpr IdentID name{1};
  ScopedSymbolTable symbols;
  symbols.push_scope();
  symbols.define(name, ObjectName{});
  symbols.push_scope();
  CHECK_FALSE(symbols.lookup_innermost(name));
  symbols.define(name, TypedefName{});
  CHECK(std::get_if<TypedefName>(symbols.lookup(name)));
  symbols.pop();
  CHECK(std::get_if<ObjectName>(symbols.lookup(name)));
}
