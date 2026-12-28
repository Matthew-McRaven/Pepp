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
#include "core/compile/ir_tac/builder.hpp"

TEST_CASE("IL blocks and functions", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::tac;

  Function fn;
  const pepp::tc::support::SourceLocation where{pepp::tc::support::SourceFileID{1}, pepp::tc::support::Location{2, 4}};
  Builder builder(fn);
  auto *entry = fn.new_block({});
  auto *done = fn.new_block({});
  const Ref x = fn.new_tmp(ValueClass::I16);
  CHECK_THROWS_AS(builder.append_instruction({Opcode::Copy, ValueClass::I16}), std::logic_error);
  CHECK_THROWS_AS(builder.set_terminator({}), std::logic_error);
  CHECK_THROWS_AS(builder.switch_to_block(nullptr), std::logic_error);
  builder.switch_to_block(entry);
  CHECK(builder.current() == entry);
  builder.set_current_location(where);
  builder.append_instruction({Opcode::Copy, ValueClass::I16, x, {fn.get_con({i64{5}})}});
  builder.set_terminator({TerminatorOp::Jump, {}, {BlockCall{done, {x}}}});
  CHECK(builder.current() == nullptr);
  const Ref y = builder.append_block_param(done, ValueClass::I16);
  builder.switch_to_block(done);
  builder.set_terminator({TerminatorOp::Ret, y});

  CHECK(fn.entry() == fn.blocks[0]);
  CHECK(fn.entry()->terminator.successors.size() == 1);
  CHECK(fn.entry()->terminator.successors[0].block == fn.blocks[1]);
  CHECK(fn.blocks[1]->terminator.successors.empty());

  CHECK(fn.tmps.size() == 3);
  CHECK(fn.entry()->ins[0].to == x);
  CHECK(fn.locations[fn.entry()->ins[0].location().value] == where);
  CHECK(fn.blocks[1]->id == 1);
  CHECK(fn.entry()->terminator.successors[0].args[0] == x);

  CHECK(fn.get_con({i64{0}}) == zero_con);
  CHECK(fn.get_con({i64{5}}) == fn.entry()->ins[0].args[0]);
  CHECK(fn.get_con({-0.0}) != fn.get_con({0.0}));

  // Re-entering a placed block appends to it without adding it to the layout again.
  builder.switch_to_block(fn.blocks[1]);
  builder.append_instruction({Opcode::Add, ValueClass::I16, y, {y, y}});
  builder.append_instruction({Opcode::Copy, ValueClass::I16, y, {x}});
  REQUIRE(fn.blocks[1]->ins.size() == 2);
  CHECK(fn.blocks[1]->ins[0].op.opcode == Opcode::Add);
  CHECK(fn.blocks.size() == 2);
  const Ref sum = builder.append_instruction(Opcode::Add, ValueClass::I32, {x, x});
  CHECK(fn.blocks[1]->ins.back().to == sum);
  CHECK(fn.tmps[sum.index].cls == ValueClass::I32);

  // Appending must succeed after set_terminator() ends a block.
  const Ref z = builder.append_block_param(fn.blocks[1], ValueClass::I16);
  builder.append_argument(fn.entry(), 0, x);
  CHECK(fn.blocks[1]->params == std::vector{y.tmp_id(), z.tmp_id()});
  CHECK(fn.entry()->terminator.successors[0].args == std::vector{x, x});
  CHECK_THROWS_AS(builder.append_argument(fn.entry(), 1, x), std::logic_error);
}
