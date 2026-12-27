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

#include "core/compile/backend/pep10/slot_labels.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "../../ssa/parse_function.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "lowering_info.hpp"

TEST_CASE("Pep/10 slot labels", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  using namespace pepp::tc;

  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%n: i16, %m: i16) {
^start:
  %i = alloc 2 {align = 2} : (i16) -> i16
  store %n, %i : (i16, i16) -> ()
  ret
}
)",
                                           module, sources);
  AsmbContext ctx;
  StreamerBase streamer(ctx);
  ralloc::RegisterAssignment assignment{std::vector<ralloc::RegisterID>(fn.tmps.size())};
  const auto labels = backend::pep10::create_slot_labels(
      backend::pep10::compute_frame_layout(lowering_info(fn, module), assignment), ctx);
  // The parser numbers %n, %m and %i as temporaries 1, 2 and 3. Only %n is in A, so it gets no slot.
  assignment.registers[1] = backend::pep10::register_a;
  backend::pep10::append_slot_equates(
      fn, module, backend::pep10::compute_frame_layout(lowering_info(fn, module), assignment), labels, streamer);
  CHECK(labels[2]->value->value()() == 4);
  CHECK(labels[3]->value->value()() == 0);
  REQUIRE(ctx.lines().size() == 2);
  const auto comment_of = [&](std::size_t line) {
    const auto *comment = ctx.lines()[line]->typed_attribute<Comment>();
    REQUIRE(comment);
    return comment->value;
  };
  CHECK(comment_of(0) == "m");
  CHECK(comment_of(1) == "i");
}
