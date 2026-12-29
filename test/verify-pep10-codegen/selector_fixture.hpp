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
#include <functional>
#include <memory>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/function_lowering_info.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/codegen_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/peephole.hpp"
#include "core/compile/backend/pep10/redundant_loads.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/backend/pep10/static_data.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/backend/pep10/target.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/machine_cfg.hpp"
#include "core/compile/ir_tac/interpret/interpreter.hpp"
#include "core/compile/regalloc/conflict_graph.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "lowering_info.hpp"
#include "parse_function.hpp"
#include "run_main.hpp"

using namespace pepp::tc;

// Returns an assignment that puts every value of the function in memory.
inline regalloc::RegisterAssignment in_memory(const tac::Function &fn) {
  return {std::vector<regalloc::RegisterID>(fn.tmps.size())};
}

// The selection state of one function.
struct SelectorFixture {
  SelectorFixture(const tac::Function &fn, const tac::Module &module) : info(lowering_info(fn, module, true)) {
    backend::pep10::define_symbols(*ctx, module);
    labels = backend::pep10::create_slot_labels(backend::pep10::compute_frame_layout(info, in_memory(fn)), *ctx);
  }

  const backend::FunctionLoweringInfo info;
  // A pointer, since the assembler takes ownership of the context.
  std::unique_ptr<asmb::Context> ctx = std::make_unique<asmb::Context>();
  asmb::Streamer<asmb_pep::Instruction> streamer{*ctx};
  std::vector<pepp::core::symbol::Entry *> labels;
};

inline std::string context_source(const asmb::Context &ctx) {
  return fmt::format("{}", fmt::join(asmb_pep::format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
}

// Checks each instruction's CFA offset against the ADDSP and SUBSP on every path to it.
inline void check_cfa_offsets(std::span<MachineIR *const> lines) {
  using backend::pep10::Pep10Target;
  using Line = asmb_pep::InstructionLine;
  const MachineCFG graph = MachineCFG::from_lines<Pep10Target>(lines);
  std::vector<std::vector<const Line *>> blocks;
  for (const MachineBlock &block : graph.blocks()) {
    auto &instructions = blocks.emplace_back();
    for (u32 i = block.lines.lower(); i <= block.lines.upper(); ++i)
      if (const auto *line = as_instruction<Pep10Target>(*lines[i])) instructions.push_back(line);
  }
  const auto offset_follows = [](const Line *line, const Line *next) {
    const pep::SharedOpBehavior behavior = line->instruction.row->behavior;
    const bool is_add = behavior == pep::SharedOpBehavior::ADDSP;
    if (!is_add && behavior != pep::SharedOpBehavior::SUBSP) return next->cfa_offset == line->cfa_offset;
    const i64 bytes = std::get<asmb::Immediate>(line->instruction.operand).value;
    return next->cfa_offset == static_cast<u16>(line->cfa_offset + (is_add ? -bytes : bytes));
  };
  REQUIRE(!blocks.empty());
  CHECK(blocks.front().front()->cfa_offset == backend::pep10::return_address_bytes);
  for (u32 block = 0; block < blocks.size(); ++block) {
    CAPTURE(block);
    CHECK(std::ranges::adjacent_find(blocks[block], std::not_fn(offset_follows)) == blocks[block].end());
    for (const u32 successor : graph.successors(block))
      CHECK(offset_follows(blocks[block].back(), blocks[successor].front()));
  }
}

// Returns true for a copy within one slot, which final selection drops and a dry run counts in full.
inline bool is_copy_within_slot(const tac::Ins &ins, const backend::pep10::FrameLayout &frame,
                                const regalloc::RegisterAssignment &assignment) {
  if (ins.op.opcode != tac::Opcode::Copy || !ins.args[0].is_tmp()) return false;
  const u32 from = ins.args[0].tmp_id().value, to = ins.to.tmp_id().value;
  return !assignment.registers[from] && !assignment.registers[to] && frame.offsets[from] == frame.offsets[to];
}

// Returns the function's code under the assignment, and checks that the dry runs counted its size.
inline std::unique_ptr<asmb::Context> select_code(const tac::Function &fn, const tac::Module &module,
                                                  const regalloc::RegisterAssignment &assignment) {
  SelectorFixture fixture(fn, module);
  const backend::pep10::FrameLayout frame = backend::pep10::compute_frame_layout(fixture.info, assignment);
  backend::pep10::InstructionSelector selector(fixture.info, frame, fixture.labels, fixture.streamer);
  u32 dry_run_size = selector.prologue_size_in_bytes(assignment.registers);
  for (const tac::Block *block : fn.blocks)
    for (u32 i = 0; i <= block->ins.size(); ++i)
      if (i == block->ins.size() || !is_copy_within_slot(block->ins[i], frame, assignment))
        dry_run_size += selector.size_in_bytes({block, i}, assignment.registers);
  CHECK(fixture.ctx->lines().empty());
  selector.select_function(assignment.registers);
  u32 code_size = 0;
  for (const MachineIR *line : fixture.ctx->lines())
    code_size += static_cast<u32>(line->object_code_size(0).value_or(0));
  CHECK(dry_run_size == code_size);
  check_cfa_offsets(fixture.ctx->lines());
  backend::pep10::append_slot_equates(fn, module, frame, fixture.labels, fixture.streamer);
  return std::move(fixture.ctx);
}

// Checks the value left in A by main, after linking the assembly with the code and the module's data.
inline void check_code(std::string_view assembly, std::unique_ptr<asmb::Context> code, const tac::Module &module,
                       i64 expected) {
  asmb::Streamer<asmb_pep::Instruction> streamer{*code};
  backend::pep10::append_data(module, streamer);
  INFO(context_source(*code));
  CHECK(run_main(assembly, assemble_pep10(asmb::DebugLineFiles{}, {}, std::move(code))).a ==
        static_cast<u16>(expected));
}

// Returns a random assignment of the function's variables to memory, A and X. A variable stays in memory if a
// conflicting variable already has the drawn register.
inline regalloc::RegisterAssignment random_assignment(const tac::Function &fn, const regalloc::ConflictGraph &conflicts,
                                                      u32 seed) {
  constexpr std::array registers{regalloc::RegisterID{}, backend::pep10::register_a, backend::pep10::register_x};
  regalloc::RegisterAssignment ret = in_memory(fn);
  // The engine's output is the same in every standard library, but a distribution's is not.
  std::mt19937 rng(seed);
  for (u32 variable = 0; variable < conflicts.tmps.size(); ++variable) {
    const regalloc::RegisterID reg = registers[rng() % registers.size()];
    const auto holds = [&](u32 other) { return ret.registers[conflicts.tmps[other].value] == reg; };
    if (std::ranges::none_of(conflicts.graph.neighbors(variable), holds))
      ret.registers[conflicts.tmps[variable].value] = reg;
  }
  return ret;
}

// Selects instructions for the @main of the IL text with every value in memory, runs it with the module's data, and
// checks that A equals the IL interpreter's result.
inline void check_main(std::string_view il) {
  INFO(il);
  tac::Module module;
  support::SourceFileTable sources;
  const tac::Function &fn = parse_function("form out_of_ssa\n" + std::string(il), module, sources);
  const i64 expected = tac::run(module, "main").value().value.value();
  check_code({}, select_code(fn, module, in_memory(fn)), module, expected);
}

// Returns the function's code from codegen_function().
inline std::unique_ptr<asmb::Context> compile_function(const tac::Function &fn, const tac::Module &module) {
  auto ctx = std::make_unique<asmb::Context>();
  asmb::Streamer<asmb_pep::Instruction> streamer{*ctx};
  backend::pep10::define_symbols(*ctx, module);
  backend::pep10::codegen_function(fn, module, streamer);
  return ctx;
}

// Calls @f without arguments.
inline constexpr std::string_view call_f = R"(main:    CALL    f
         RET
)";

// Checks that the assembly calling @f, the first function of the IL text, computes the IL interpreter's result for
// @main under random assignments and with codegen_function(). The assembly must export each function called by @f.
inline void check_random_assignments(std::string_view il, std::string_view assembly, u32 seed_count = 50) {
  tac::Module module;
  support::SourceFileTable sources;
  parse_module("form out_of_ssa\n" + std::string(il), module, sources);
  const i64 expected = tac::run(module, "main").value().value.value();
  // The assembly defines the other functions.
  for (const auto &other : module.functions | std::views::drop(1)) other->linkage = tac::Linkage::AvailableExternally;
  const tac::Function &fn = *module.functions[0];
  const backend::FunctionLoweringInfo info = lowering_info(fn, module);
  const regalloc::ConflictGraph conflicts = regalloc::build_conflict_graph(
      fn, info.instruction_cfg, info.liveness, info.base_offsets, info.use_defs, backend::pep10::word_bytes);
  // 50 seeds reach all 13 assignments of three values that live throughout @f, if they are its first variables.
  for (u32 seed = 0; seed < seed_count; ++seed) {
    CAPTURE(seed);
    check_code(assembly, select_code(fn, module, random_assignment(fn, conflicts, seed)), module, expected);
  }
  check_code(assembly, compile_function(fn, module), module, expected);

  // Check the offsets again after the passes that delete or replace instructions.
  const auto optimized = compile_function(fn, module);
  MachineFunction *function = optimized->make_function(0);
  backend::pep10::remove_redundant_loads(*function, *optimized);
  backend::pep10::run_peephole(*function, *optimized);
  check_cfa_offsets(function->lines);
}
