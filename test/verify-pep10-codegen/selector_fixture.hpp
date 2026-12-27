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
#pragma once

#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <random>
#include <string>
#include <string_view>
#include <vector>
#include "../core/compile/backend/pep10/run_main.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/lower_function.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/backend/pep10/static_data.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/langs/asmb_pep/text_format.hpp"

using namespace pepp::tc;

// Returns an assignment that puts every value of the function in memory.
inline ralloc::RegisterAssignment in_memory(const ssa::Function &fn) {
  return {std::vector<ralloc::RegisterID>(fn.tmps.size())};
}

// The selection state of one function.
struct SelectorFixture {
  SelectorFixture(const ssa::Function &fn, const ssa::Module &module)
      : info{.fn = fn, .module = module, .reorder_blocks = true} {
    backend::pep10::define_symbols(ctx, module);
    labels = backend::pep10::create_slot_labels(backend::pep10::compute_frame_layout(info, in_memory(fn)), ctx);
  }

  const backend::pep10::FunctionLoweringInfo info;
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  std::vector<pepp::core::symbol::Entry *> labels;
};

inline std::string context_source(const AsmbContext &ctx) {
  return fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
}

// Returns true for a copy within one slot, which final selection drops and a dry run counts in full.
inline bool is_copy_within_slot(const ssa::Ins &ins, const backend::pep10::FrameLayout &frame,
                                const ralloc::RegisterAssignment &assignment) {
  if (ins.op.op != ssa::Op::Copy || !ins.args[0].is_tmp()) return false;
  const u32 from = ins.args[0].tmp_id().value, to = ins.to.tmp_id().value;
  return !assignment.registers[from] && !assignment.registers[to] && frame.offsets[from] == frame.offsets[to];
}

// Returns Pep/10 source for the function, using the assignment's registers. Checks the dry-run sizes against the code.
inline std::string select_source(const ssa::Function &fn, const ssa::Module &module,
                                 const ralloc::RegisterAssignment &assignment) {
  SelectorFixture fixture(fn, module);
  const backend::pep10::FrameLayout frame = backend::pep10::compute_frame_layout(fixture.info, assignment);
  backend::pep10::InstructionSelector selector(fixture.info, frame, fixture.labels, fixture.streamer);
  u32 dry_run_size = selector.prologue_size_in_bytes(assignment.registers);
  for (const ssa::Block *block : fn.blocks)
    for (u32 i = 0; i <= block->ins.size(); ++i)
      if (i == block->ins.size() || !is_copy_within_slot(block->ins[i], frame, assignment))
        dry_run_size += selector.size_in_bytes({block, i}, assignment.registers);
  CHECK(fixture.ctx.lines().empty());
  selector.select_function(assignment.registers);
  u32 code_size = 0;
  for (const MachineIR *line : fixture.ctx.lines()) code_size += static_cast<u32>(line->object_size(0).value_or(0));
  CHECK(dry_run_size == code_size);
  backend::pep10::append_slot_equates(fn, module, frame, fixture.labels, fixture.streamer);
  return context_source(fixture.ctx);
}

// Returns Pep/10 source for the module's data definitions.
inline std::string data_source(const ssa::Module &module) {
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  backend::pep10::define_symbols(ctx, module);
  backend::pep10::place_data(module, streamer);
  return context_source(ctx);
}

// Returns a random assignment of the function's variables to memory, A and X. A variable stays in memory if a
// conflicting variable already has the drawn register.
inline ralloc::RegisterAssignment random_assignment(const ssa::Function &fn, const ralloc::ConflictGraph &conflicts,
                                                    u32 seed) {
  constexpr std::array registers{ralloc::RegisterID{}, backend::pep10::register_a, backend::pep10::register_x};
  ralloc::RegisterAssignment ret = in_memory(fn);
  // The engine's output is the same in every standard library, but a distribution's is not.
  std::mt19937 rng(seed);
  for (u32 variable = 0; variable < conflicts.tmps.size(); ++variable) {
    const ralloc::RegisterID reg = registers[rng() % registers.size()];
    const auto holds = [&](u32 other) { return ret.registers[conflicts.tmps[other].value] == reg; };
    if (std::ranges::none_of(conflicts.graph.neighbors(variable), holds))
      ret.registers[conflicts.tmps[variable].value] = reg;
  }
  return ret;
}

// Selects instructions for the @main of the IL text with every value in memory, appends the module's data, runs the
// program, and checks that A equals the IL interpreter's result.
inline void check_main(std::string_view il) {
  INFO(il);
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function("form tac\n" + std::string(il), module, sources);
  const i64 expected = ssa::run(module, "main").value().value.value();

  const std::string source = select_source(fn, module, in_memory(fn)) + "\n" + data_source(module);
  CHECK(run_main(source).a == static_cast<u16>(expected));
}

// Calls @f without arguments.
inline constexpr std::string_view call_f = R"(main:    CALL    f
         RET
)";

// Selects @f, the first function of the IL text, under random assignments and then with lower_function(). Appends each
// selection's code and the module's data to the caller's assembly, runs it, and checks that A equals the IL
// interpreter's result for @main. Three values that live throughout a function have 13 possible assignments to memory,
// A and X. If those values are the first variables, 50 seeds reach all of them. A test of wide values may pass fewer
// seeds, since only its other values vary between assignments.
inline void check_random_assignments(std::string_view il, std::string_view assembly, u32 seed_count = 50) {
  ssa::Module module;
  support::SourceFileTable sources;
  parse_module("form tac\n" + std::string(il), module, sources);
  const i64 expected = ssa::run(module, "main").value().value.value();
  const ssa::Function &fn = *module.functions[0];
  const backend::pep10::FunctionLoweringInfo info{.fn = fn, .module = module};
  const ralloc::ConflictGraph conflicts =
      ralloc::build_conflict_graph(fn, info.instruction_cfg, info.liveness, info.base_offsets, info.use_defs);
  const std::string data = data_source(module);
  const auto check = [&](const std::string &code) {
    const std::string source = std::string(assembly) + code + "\n" + data;
    CHECK(run_main(source).a == static_cast<u16>(expected));
  };
  for (u32 seed = 0; seed < seed_count; ++seed) {
    CAPTURE(seed);
    check(select_source(fn, module, random_assignment(fn, conflicts, seed)));
  }
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  backend::pep10::define_symbols(ctx, module);
  backend::pep10::lower_function(fn, module, streamer);
  check(context_source(ctx));
}
