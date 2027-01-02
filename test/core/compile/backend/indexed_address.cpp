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

#include "core/compile/backend/indexed_address.hpp"
#include <catch/catch.hpp>
#include <optional>
#include <vector>
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "parse_function.hpp"

TEST_CASE("Indexed addresses", "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using tac::IndexedAddress;

  tac::Module module;
  support::SourceFileTable sources;
  const tac::Function &fn = parse_function(R"(define @f(%i: i16) -> i16 {
^start:
  %array = alloc 8 {align = 2} : (i16) -> i16
  %field = add %array, 2 : (i16, i16) -> i16
  %two = copy 2 : (i16) -> i16
  %loaded = add %field, %i : (i16, i16) -> i16
  %x = load %loaded : (i16) -> i16
  %stored = add %i, %array : (i16, i16) -> i16
  store %x, %stored : (i16, i16) -> ()
  %constant = add %array, %two : (i16, i16) -> i16
  store %x, %constant : (i16, i16) -> ()
  %global = add @g, %i : (i16, i16) -> i16
  store %x, %global : (i16, i16) -> ()
  %member = add %i, 4 : (i16, i16) -> i16
  store %x, %member : (i16, i16) -> ()
  %escaped = add %array, %i : (i16, i16) -> i16
  store %escaped, @g : (i16, i16) -> ()
  %reused = add %array, %i : (i16, i16) -> i16
  store %x, %reused : (i16, i16) -> ()
  store %x, %reused : (i16, i16) -> ()
  %far = add %array, %i : (i16, i16) -> i16
  jump ^later
^later:
  %y = load %far : (i16) -> i16
  store %y, %member : (i16, i16) -> ()
  ret %y
}
)",
                                           module, sources);
  const tac::ControlFlowGraph cfg(fn);
  const tac::UseDefLists use_defs(fn);
  const tac::BaseOffsets base_offsets(fn, cfg, use_defs);
  const tac::TmpID array = find_tmp(fn, module, "array"), i = find_tmp(fn, module, "i");
  std::vector<std::optional<IndexedAddress>> expected(fn.tmps.size());
  expected[find_tmp(fn, module, "loaded").value] = IndexedAddress{{array, 2}, i};
  expected[find_tmp(fn, module, "stored").value] = IndexedAddress{{array, 0}, i};
  expected[find_tmp(fn, module, "global").value] = IndexedAddress{{module.names.find("g"), 0}, i};
  expected[find_tmp(fn, module, "member").value] = IndexedAddress{{{}, 4}, i};
  // Each other pointer has a constant offset, is stored, or points into %array with two uses or a use in another block.
  CHECK(backend::find_indexed_addresses(fn, base_offsets, use_defs) == expected);
}
