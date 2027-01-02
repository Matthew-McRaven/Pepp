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
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_machine/attr/comment.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"
#include "lowering_info.hpp"
#include "parse_function.hpp"

TEST_CASE("Pep/10 slot labels", "[scope:core][scope:core.compile][scope:core.compile.backend][kind:unit][arch:pep10]") {
  using namespace pepp::tc;

  tac::Module module;
  support::SourceFileTable sources;
  parse_module(R"(define @f(%n: i16, %m: i16) {
^start:
  %i = alloc 2 {align = 2} : (i16) -> i16
  %x = alloc 2 {align = 2} : (i16) -> i16
  store %n, %i : (i16, i16) -> ()
  store @x, %x : (i16, i16) -> ()
  %a = add %m, 1 : (i16, i16) -> i16
  store %a, %i : (i16, i16) -> ()
  %b = add %m, 2 : (i16, i16) -> i16
  store %b, %i : (i16, i16) -> ()
  ret
}
define @g(%m: i16) {
^start:
  ret
}
)",
               module, sources);
  const tac::Function &fn = *module.functions[0];
  asmb::Context ctx;
  asmb::StreamerBase streamer(ctx);
  regalloc::RegisterAssignment assignment{std::vector<regalloc::RegisterID>(fn.tmps.size())};
  auto labels = backend::pep10::create_slot_labels(
      backend::pep10::compute_frame_layout(lowering_info(fn, module), assignment), ctx);
  const std::size_t m = find_tmp(fn, module, "m").value, i = find_tmp(fn, module, "i").value,
                    x = find_tmp(fn, module, "x").value, a = find_tmp(fn, module, "a").value,
                    b = find_tmp(fn, module, "b").value;
  // Only %n is in A, so it gets no slot.
  assignment.registers[find_tmp(fn, module, "n").value] = backend::pep10::register_a;
  const auto frame = backend::pep10::compute_frame_layout(lowering_info(fn, module), assignment);
  backend::pep10::replace_slot_labels(fn, module, frame, backend::pep10::find_slot_names(module), labels, ctx);
  backend::pep10::append_slot_equates(fn, module, frame, labels, streamer);
  CHECK(numeric_value(*labels[m]) == 8);
  CHECK(numeric_value(*labels[i]) == 0);
  CHECK(labels[i]->name == "i");
  CHECK(frame.offsets[a] == frame.offsets[b]);
  // These keep .L labels, since @g has an %m too, @x is a symbol, and %a and %b share a slot.
  for (const std::size_t tmp : {m, x, a, b}) CHECK(asmb::is_local_label(*labels[tmp]));
  REQUIRE(ctx.lines().size() == 5);
  const auto comment_of = [&](std::size_t line) {
    const auto *comment = ctx.lines()[line]->typed_attribute<Comment>();
    REQUIRE(comment);
    return comment->value;
  };
  CHECK(comment_of(0) == "m");
  CHECK_FALSE(ctx.lines()[1]->typed_attribute<Comment>());
  CHECK(comment_of(2) == "x");
}
