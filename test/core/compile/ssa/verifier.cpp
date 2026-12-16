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

#include "core/compile/ssa/verifier.hpp"
#include <catch/catch.hpp>
#include "core/compile/ssa/builder.hpp"

TEST_CASE("IL verifier", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // The reader rejects an undefined block, so only a Builder can make a jump to a block never placed.
  Module module;
  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block(module.names.intern("start"));
  Block *unplaced = builder.new_block(module.names.intern("lost"));
  builder.place_jump(start, {JumpOp::Jump, {}, {BlockCall{unplaced}}});
  const auto errors = verify(fn, module);
  REQUIRE(errors.size() == 1);
  CHECK(errors[0].code == VerifierErrorCode::Block_Invalid);
  CHECK(errors[0].block == start);
  CHECK(errors[0].ins == 0);
}
