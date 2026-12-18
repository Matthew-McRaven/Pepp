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
#include <stdexcept>
#include <vector>
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/module.hpp"

TEST_CASE("IL blocks, functions and modules", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;

  Module unit;
  Ref x, y;
  const pepp::tc::support::SourceLocation where{pepp::tc::support::SourceFileID{1}, pepp::tc::support::Location{2, 4}};
  const auto build = [&](Function &fn) {
    Builder builder(fn);
    auto *start = builder.new_block(unit.names.intern("start"));
    auto *done = builder.new_block(unit.names.intern("done"));
    x = builder.new_tmp(ValueClass::I16);
    CHECK_THROWS_AS(builder.place({Op::Copy, ValueClass::I16}), std::logic_error);
    CHECK_THROWS_AS(builder.place_jump({}), std::logic_error);
    CHECK_THROWS_AS(builder.switch_to_block(nullptr), std::logic_error);
    builder.switch_to_block(start);
    CHECK(builder.current() == start);
    builder.set_current_location(where);
    builder.place({Op::Copy, ValueClass::I16, x, {builder.get_con({i64{5}})}});
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{done, {x}}}});
    CHECK(builder.current() == nullptr);
    y = builder.append_block_param(done, ValueClass::I16);
    builder.switch_to_block(done);
    builder.place_jump({JumpOp::Ret, y});
  };

  {
    Function fn;
    fn.name = unit.names.intern("main");
    build(fn);
    CHECK(fn.start() == fn.blocks[0]);
    CHECK(fn.start()->jump.successors().size() == 1);
    CHECK(fn.start()->jump.successors()[0].block == fn.blocks[1]);
    CHECK(fn.blocks[1]->jump.successors().empty());
    Jump branch{JumpOp::Brif};
    CHECK(branch.successors().size() == 2);

    CHECK(fn.tmps.size() == 3);
    CHECK(fn.start()->ins[0].to == x);
    CHECK(fn.locations[fn.start()->ins[0].location().value] == where);
    CHECK(fn.blocks[1]->id == 1);
    CHECK(fn.start()->jump.targets[0].args[0] == x);

    Builder builder(fn);
    CHECK(builder.get_con({i64{0}}) == zero_con);
    CHECK(builder.get_con({i64{5}}) == fn.start()->ins[0].args[0]);
    CHECK(builder.get_con({-0.0}) != builder.get_con({0.0}));

    // Re-entering a placed block appends to it without adding it to the layout again.
    builder.switch_to_block(fn.blocks[1]);
    builder.place({Op::Add, ValueClass::I16, y, {y, y}});
    builder.place({Op::Copy, ValueClass::I16, y, {x}});
    REQUIRE(fn.blocks[1]->ins.size() == 2);
    CHECK(fn.blocks[1]->ins[0].op.op == Op::Add);
    CHECK(fn.blocks.size() == 2);
    const Ref sum = builder.place(Op::Add, ValueClass::I32, {x, x});
    CHECK(fn.blocks[1]->ins.back().to == sum);
    CHECK(fn.tmps[sum.index].cls == ValueClass::I32);

    // Appending must succeed after place_jump() ends a block.
    const Ref z = builder.append_block_param(fn.blocks[1], ValueClass::I16);
    builder.append_argument(fn.start(), 0, x);
    CHECK(fn.blocks[1]->params == std::vector{y.tmp_id(), z.tmp_id()});
    CHECK(fn.start()->jump.targets[0].args == std::vector{x, x});
    CHECK_THROWS_AS(builder.append_argument(fn.start(), 1, x), std::logic_error);
  }

  // The module owns the names, so they outlive the function that used them.
  CHECK(unit.names.text(unit.names.find("main")) == "main");
  Function other;
  build(other);
  CHECK(other.start()->name == unit.names.find("start"));
  CHECK(unit.names.size() == 3);
}
