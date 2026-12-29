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

#include "core/compile/backend/block_placement.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "parse_function.hpp"

TEST_CASE("Loop rotation", "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:*]") {
  using namespace pepp::tc;

  // Only ^outer and ^inner rotate, since ^unsigned continues on ult, and ^bottom already tests at its end.
  const auto is_predicate_legal = [](ssa::Predicate predicate) { return predicate != ssa::Predicate::Ult; };
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(form tac
define @f(%n: i16) {
^start:
  jump ^outer
^outer:
  brif cmp.slt %n, 9 : (i16, i16), ^inner, ^unsigned
^inner:
  brif cmp.eq %n, 5 : (i16, i16), ^latch, ^body
^body:
  jump ^inner
^latch:
  jump ^outer
^unsigned:
  brif cmp.ult %n, 9 : (i16, i16), ^count, ^bottom
^count:
  jump ^unsigned
^bottom:
  brif %n, ^bottom, ^done
^done:
  ret
}
)",
                                           module, sources);
  std::vector<std::string_view> names;
  for (const ssa::Block *block :
       backend::rotate_loops(fn, ssa::LoopInfo(fn, ssa::ControlFlowGraph(fn)), is_predicate_legal))
    names.push_back(module.names.text(block->name));
  CHECK(names == std::vector<std::string_view>{"start", "body", "inner", "latch", "outer", "unsigned", "count",
                                               "bottom", "done"});
}
