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
#include "core/langs/asmb/streamer.hpp"
#include <algorithm>
#include <catch.hpp>
#include <stdexcept>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

TEST_CASE("Streamer trial checkpoints", "[scope:core][scope:core.langs][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  AsmbContext ctx;
  Streamer<PepInstruction> writer(ctx);
  const auto source = ctx.sources().find_or_add("trial.c");
  const support::SourceLocation initial_loc{source, {support::Location{1, 0}, support::Location{1, 4}}};
  const support::SourceLocation trial_loc{source, {support::Location{9, 0}, support::Location{9, 4}}};
  const auto *br = pep::row_of(pep::pep10::instructions, "BR");
  const auto *ret = pep::row_of(pep::pep10::instructions, "RET");

  SECTION("rollback restores lines and location, and leaves created local labels") {
    writer.set_current_location(initial_loc);
    MachineIR *leading = writer.append_comment("lead");
    auto *first = ctx.local_symbol();

    StreamerBase::Checkpoint trial(writer);
    CHECK(writer.in_trial());
    writer.set_current_location(trial_loc);
    writer.append_section(".data", SectionFlags(true, true, false, false));
    writer.append_instruction(PepInstruction{
        .row = br,
        .mode = pep::AddrMode::I,
        .operand = SymbolReference{.target = {.symbol = first}, .size = 2},
    });
    auto *second = ctx.local_symbol();
    writer.append_label(second);
    trial.rollback();

    CHECK(!writer.in_trial());
    CHECK(writer.current_location() == initial_loc);
    CHECK(std::ranges::equal(ctx.lines(), IRProgram{leading}));
    CHECK_THROWS_AS(trial.commit(), std::logic_error);
    CHECK_THROWS_AS(trial.rollback(), std::logic_error);

    auto *equate = writer.append_equate(first, Immediate{.value = 10, .size = 2, .radix = Radix::UnsignedDecimal});
    auto *built = ctx.make_line<EmptyLine>();
    built->location = trial_loc;
    writer.append_line(built);
    CHECK(std::ranges::equal(ctx.lines(), IRProgram{leading, equate, built}));
    CHECK(equate->location == initial_loc);
    CHECK(built->location == trial_loc);
    CHECK(ctx.symbol_table()->get(second->name).value().get() == second);
  }

  SECTION("commit keeps changes on explicit close and on scope exit") {
    auto *global_sym = ctx.symbol_table()->define("global").get();
    global_sym->binding = pepp::core::symbol::Binding::Global;

    StreamerBase::Checkpoint committed(writer);
    writer.append_instruction(PepInstruction{.row = ret, .mode = pep::AddrMode::Unary});
    committed.commit();
    CHECK(!writer.in_trial());
    CHECK_THROWS_AS(committed.rollback(), std::logic_error);
    writer.append_label(global_sym);

    {
      StreamerBase::Checkpoint scoped(writer);
      writer.append_instruction(PepInstruction{.row = ret, .mode = pep::AddrMode::Unary});
    }
    CHECK(!writer.in_trial());
    CHECK(ctx.lines().size() == 3);
  }

  SECTION("trials reject nesting, non-local symbols, and stale-arena rollback") {
    auto *global_sym = ctx.symbol_table()->define("global").get();
    global_sym->binding = pepp::core::symbol::Binding::Global;
    auto *static_local = ctx.symbol_table()->define("main.0").get();
    auto *bad_line = ctx.make_line<EmptyLine>();
    bad_line->insert<SymbolDeclaration>(ctx.arena(), global_sym);

    writer.append_comment("anchor");
    {
      StreamerBase::Checkpoint trial(writer);
      CHECK_THROWS_AS(StreamerBase::Checkpoint(writer), std::logic_error);
      CHECK_THROWS_AS(writer.append_label(global_sym), std::logic_error);
      CHECK_THROWS_AS(writer.append_equate(global_sym, Operand{}), std::logic_error);
      CHECK_THROWS_AS(writer.append_label(static_local), std::logic_error);
      CHECK_THROWS_AS(writer.append_equate(static_local, Operand{}), std::logic_error);
      CHECK_THROWS_AS(writer.append_line(bad_line), std::logic_error);
      ctx.arena().reset();
      CHECK_THROWS_AS(trial.rollback(), std::logic_error);
      CHECK(writer.in_trial());
    }
    CHECK(!writer.in_trial());
  }
}
