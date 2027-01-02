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
#include "core/compile/ir_tac/tac_counters.hpp"
#include <catch/catch.hpp>
#include "core/compile/ir_tac/builder.hpp"
#include "parse_function.hpp"

TEST_CASE("IL counters", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::tac;
  Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_module(R"(define @f(%a: i16) -> i16 {
^start:
  %x = alloc 4 {align = 2, loc = ["f.c", 3, 5]} : (i16) -> i16
  %y = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  store %a, %x : (i16, i16) -> ()
  %v = load %x : (i16) -> i16
  %m = call @__mulhi3(%v, %a) : (i16, i16) -> i16
  %r = call @g(%m) : (i16) -> i16
  %u = add undef, undef : (i16, i16) -> i16
  %w = add %u, 1 : (i16, i16) -> i16
  jump ^next(undef)

^next(%p: i16):
  ret %p
}

define @g(%a: i16) -> i16 {
^start:
  ret %a
}
)",
               module, sources);

  // Tmps excludes a temporary without a definition.
  module.functions[0]->new_tmp(ValueClass::I16);

  pepp::tc::remarks::PassLog log;
  record_run(log, Pass::Input, module);
  count_run(log.runs.back(), module);
  REQUIRE(log.runs.size() == 1);
  const auto &run = log.runs[0];
  CHECK(run.pass == Pass::Input);
  REQUIRE(run.counters.size() == std::to_underlying(TACCounter::Count));
  CHECK(run.counters[std::to_underlying(TACCounter::Blocks)] == 3);
  REQUIRE(run.functions.size() == 2);
  CHECK(run.functions[1].name == "g");
  CHECK(run.functions[1].counters == count_tac(*module.functions[1], module));

  const auto &f = run.functions[0];
  CHECK(f.name == "f");
  const auto counter = [&](TACCounter id) { return f.counters[std::to_underlying(id)]; };
  CHECK(counter(TACCounter::Instructions) == 8);
  CHECK(counter(TACCounter::Blocks) == 2);
  CHECK(counter(TACCounter::BlockParams) == 2);
  CHECK(counter(TACCounter::Tmps) == 9);
  CHECK(counter(TACCounter::SlotBytes) == 6);
  CHECK(counter(TACCounter::RuntimeCalls) == 1);
  CHECK(counter(TACCounter::MissingLocations) == 7);
  CHECK(counter(TACCounter::UndefUses) == 3);
  CHECK(f.counters[opcode_counter(Opcode::Call)] == 2);
  CHECK(f.counters[opcode_counter(Opcode::Nop)] == 1);
  CHECK(f.counters[terminator_counter(TerminatorOp::Jump)] == 1);
  CHECK(f.counters[terminator_counter(TerminatorOp::Ret)] == 1);
  CHECK(f.counters[terminator_counter(TerminatorOp::Brif)] == 0);
  CHECK(tac_counter_name(opcode_counter(Opcode::Load)) == "load");
  CHECK(tac_counter_name(terminator_counter(TerminatorOp::Trap)) == "trap");
  CHECK(tac_counter_name(std::to_underlying(TACCounter::Count)).empty());
}
