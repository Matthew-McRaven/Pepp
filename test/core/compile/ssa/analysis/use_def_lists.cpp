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
#include <catch/catch.hpp>
#include <vector>
#include "../parse_function.hpp"

TEST_CASE("IL use and definition lists", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Break SSA form on purpose to count two definitions of %x.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  Function &fn = parse_function(R"(define @f() -> i16 {
^start:
  %x = copy 0 : (i16) -> i16
  jump ^loop(%x)

^loop(%p: i16):
  %x = add %x, %x : (i16, i16) -> i16
  call @g(%p, %x) : (i16, i16) -> ()
  brif %p, ^loop(%x), ^done

^done:
  ret %p
}
)",
                                module, sources);
  const Block *start = find_block(fn, module, "start");
  const Block *loop = find_block(fn, module, "loop");
  const Block *done = find_block(fn, module, "done");
  const TmpID x = find_tmp(fn, module, "x");
  const TmpID p = find_tmp(fn, module, "p");
  const TmpID unused = fn.new_tmp(ValueClass::I16).tmp_id();

  const UseDefLists lists(fn);
  CHECK(lists.def_count(x) == 2);
  CHECK(lists.def_block(x) == loop);
  CHECK(lists.def_ins(x) == &loop->ins[0]);
  CHECK(lists.def_count(p) == 1);
  CHECK(lists.def_block(p) == loop);
  CHECK(lists.def_ins(p) == nullptr);
  CHECK(lists.def_count(unused) == 0);
  CHECK(lists.def_block(unused) == nullptr);
  CHECK(lists.uses(unused).empty());

  const std::vector<Use> x_uses{{UseKind::SuccessorArgument, {start, 1}},
                                {UseKind::Ins, {loop, 0}},
                                {UseKind::Ins, {loop, 0}},
                                {UseKind::Ins, {loop, 1}},
                                {UseKind::SuccessorArgument, {loop, 2}}};
  CHECK(std::ranges::equal(lists.uses(x), x_uses));
  const std::vector<Use> p_uses{
      {UseKind::Ins, {loop, 1}}, {UseKind::Terminator, {loop, 2}}, {UseKind::Terminator, {done, 0}}};
  CHECK(std::ranges::equal(lists.uses(p), p_uses));
}
