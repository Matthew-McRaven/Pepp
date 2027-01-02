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
#include "core/compile/conditional_stack.hpp"
#include <catch/catch.hpp>

using pepp::tc::ConditionalStack;
using Error = ConditionalStack::Error;

TEST_CASE("Conditional groups pick one branch and report stray directives",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  ConditionalStack stack;
  SECTION("Offer later groups until one is taken") {
    stack.on_if(false);
    CHECK(stack.skipping());
    CHECK(stack.on_elseif() == true);
    CHECK(stack.skipping());
    CHECK(stack.on_elseif() == true);
    stack.take_group();
    CHECK(!stack.skipping());
    CHECK(stack.on_elseif() == false);
    CHECK(stack.skipping());
    CHECK(stack.on_else());
    CHECK(stack.skipping());
    CHECK(stack.on_endif());
    CHECK(stack.depth() == 0);
  }
  SECTION("An else takes the branch only if no group was") {
    stack.on_if(false);
    CHECK(stack.on_else());
    CHECK(!stack.skipping());
    CHECK(stack.on_else() == std::unexpected(Error::MultipleElse));
    CHECK(stack.on_elseif() == std::unexpected(Error::UnmatchedElseif));
  }
  SECTION("Directives outside a group are errors") {
    CHECK(stack.on_elseif() == std::unexpected(Error::UnmatchedElseif));
    CHECK(stack.on_else() == std::unexpected(Error::UnmatchedElse));
    CHECK(stack.on_endif() == std::unexpected(Error::UnmatchedEndif));
  }
}
