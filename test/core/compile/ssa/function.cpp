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
#include <array>
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"

TEST_CASE("IL blocks, functions and modules", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Module unit;
  const auto build = [&](Function &fn) {
    auto *start = fn.arena.make<Block>();
    auto *done = fn.arena.make<Block>();
    start->name = unit.names.intern("start");
    done->name = unit.names.intern("done");
    start->jump = {JumpOp::Jmp, {}, {}, {done, nullptr}};
    done->jump = {JumpOp::Ret, {Encoding::Bits, 32}, Ref::integer(5)};
    const std::array order{start, done};
    fn.blocks = fn.arena.copy_array<Block *>(order);
  };

  {
    Function fn;
    fn.name = unit.names.intern("main");
    build(fn);
    CHECK(fn.start() == fn.blocks[0]);
    CHECK(fn.start()->jump.successors().size() == 1);
    CHECK(fn.start()->jump.successors()[0] == fn.blocks[1]);
    CHECK(fn.blocks[1]->jump.successors().empty());
    Jump branch{JumpOp::Jnz};
    CHECK(branch.successors().size() == 2);
  }

  // The module owns the names, so they outlive the function that used them.
  CHECK(unit.names.text(unit.names.find("main")) == "main");
  Function other;
  build(other);
  CHECK(other.start()->name == unit.names.find("start"));
  CHECK(unit.names.size() == 3);
}
