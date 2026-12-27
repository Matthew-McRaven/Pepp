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

#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL use and definition lists", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Function fn;
  Builder builder(fn);
  Block *entry = fn.new_block({});
  Block *loop = fn.new_block({});
  Block *done = fn.new_block({});
  const Ref x = fn.new_tmp(ValueClass::I16);
  const Ref p = builder.append_block_param(loop, ValueClass::I16);
  const Ref unused = fn.new_tmp(ValueClass::I16);

  // Break SSA form on purpose to count two definitions of x.
  builder.switch_to_block(entry);
  builder.place({Opcode::Copy, ValueClass::I16, x, {zero_con}});
  builder.place_terminator({TerminatorOp::Jump, {}, {BlockCall{loop, {x}}}});
  builder.switch_to_block(loop);
  builder.place({Opcode::Add, ValueClass::I16, x, {x, x}});
  std::array passed{p, x};
  std::array params{AbiParam{{Encoding::Bits, 16}}, AbiParam{{Encoding::Bits, 16}}};
  const Ref site = fn.new_call_site({.args = passed, .signature = {.params = params}});
  builder.place({Opcode::Call, ValueClass::None, {}, {zero_con, site}});
  builder.place_terminator({TerminatorOp::Brif, p, {BlockCall{loop, {x}}, BlockCall{done}}});
  builder.switch_to_block(done);
  builder.place_terminator({TerminatorOp::Ret, p});

  const UseDefLists lists(fn);
  CHECK(lists.def_count(x.tmp_id()) == 2);
  CHECK(lists.def_block(x.tmp_id()) == loop);
  CHECK(lists.def_ins(x.tmp_id()) == &loop->ins[0]);
  CHECK(lists.def_count(p.tmp_id()) == 1);
  CHECK(lists.def_block(p.tmp_id()) == loop);
  CHECK(lists.def_ins(p.tmp_id()) == nullptr);
  CHECK(lists.def_count(unused.tmp_id()) == 0);
  CHECK(lists.def_block(unused.tmp_id()) == nullptr);
  CHECK(lists.uses(unused.tmp_id()).empty());

  const std::vector<Use> x_uses{{UseKind::SuccessorArgument, {entry, 1}},
                                {UseKind::Ins, {loop, 0}},
                                {UseKind::Ins, {loop, 0}},
                                {UseKind::Ins, {loop, 1}},
                                {UseKind::SuccessorArgument, {loop, 2}}};
  CHECK(std::ranges::equal(lists.uses(x.tmp_id()), x_uses));
  const std::vector<Use> p_uses{
      {UseKind::Ins, {loop, 1}}, {UseKind::Terminator, {loop, 2}}, {UseKind::Terminator, {done, 0}}};
  CHECK(std::ranges::equal(lists.uses(p.tmp_id()), p_uses));
}
