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
#include "core/compile/ir_ssa/pass_manager.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <fmt/format.h>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "core/compile/ir_ssa/analysis/function_analyses.hpp"
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_contracts.hpp"
#include "core/compile/ir_ssa/transforms/build_ssa.hpp"
#include "core/compile/ir_ssa/transforms/build_tac.hpp"
#include "core/compile/ir_ssa/transforms/coalesce_stack_slots.hpp"
#include "core/compile/ir_ssa/transforms/global_code_motion.hpp"
#include "core/compile/ir_ssa/transforms/global_value_numbering.hpp"
#include "core/compile/ir_ssa/transforms/inline_functions.hpp"
#include "core/compile/ir_ssa/transforms/libcalls.hpp"
#include "core/compile/ir_ssa/transforms/lower_switches.hpp"
#include "core/compile/ir_ssa/transforms/place_blocks.hpp"
#include "core/compile/ir_ssa/transforms/promote.hpp"
#include "core/compile/ir_ssa/transforms/redundant_loads.hpp"
#include "core/compile/ir_ssa/transforms/simplify_cfg.hpp"
#include "core/compile/ir_ssa/transforms/simplify_jumps.hpp"
#include "core/compile/ir_ssa/transforms/sroa.hpp"
#include "core/compile/ir_ssa/transforms/strength_reduction.hpp"
#include "core/compile/ir_ssa/transforms/tail_recursion.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include "core/compile/ir_ssa/transforms/wide_integers.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

namespace pepp::tc::ssa {
namespace {

template <typename Exception = std::logic_error>
void require_no_errors(Pass pass, const Module &module, const Function &fn, std::span<const VerifierError> errors) {
  if (errors.empty()) return;
  const auto &error = errors.front();
  const auto *block = block_of(error.subject);
  const auto block_name = block ? fmt::format(" ^{}", module.names.text(block->name)) : std::string{};
  throw Exception(fmt::format("@{}{}: {} (after {})", module.names.text(fn.name), block_name,
                              to_string(error.code, error.argument), pass_name(pass)));
}

void run_pass(Module &module, Pass pass, PassContext &context) {
  switch (pass) {
  case Pass::BuildSSA:
    for (const auto &fn : module.functions)
      require_no_errors(pass, module, *fn, build_ssa(*fn, module, &context));
    break;
  case Pass::BuildTAC:
    for (const auto &fn : module.functions) build_tac(*fn);
    break;
  case Pass::CoalesceStackSlots:
    for (const auto &fn : module.functions) coalesce_stack_slots(*fn, module.layout, &context);
    break;
  case Pass::EliminateRedundantLoads: eliminate_redundant_loads(module, &context); break;
  case Pass::ExpandLibcalls: expand_libcalls(module); break;
  case Pass::ExpandWideIntegers: expand_wide_integers(module, &context); break;
  case Pass::GlobalCodeMotion:
    for (const auto &fn : module.functions) global_code_motion(*fn, &context);
    break;
  case Pass::GlobalValueNumbering:
    for (const auto &fn : module.functions) global_value_numbering(*fn, module.layout, &context);
    break;
  case Pass::Inline: inline_functions(module, &context); break;
  case Pass::Promote:
    for (const auto &fn : module.functions)
      require_no_errors<std::runtime_error>(pass, module, *fn, promote(*fn, module, &context));
    break;
  case Pass::RemoveUnreachableBlocks:
    for (const auto &fn : module.functions) remove_unreachable_blocks(*fn);
    break;
  case Pass::ScalarReplacementOfAggregates:
    for (const auto &fn : module.functions) sroa(*fn, module.layout, &context);
    break;
  case Pass::SimplifyCFG:
    for (const auto &fn : module.functions) simplify_cfg(*fn, &context);
    break;
  case Pass::SimplifyJumps:
    for (const auto &fn : module.functions) simplify_jumps(*fn);
    break;
  case Pass::LowerSwitches:
    for (const auto &fn : module.functions) lower_switches(*fn);
    break;
  case Pass::StrengthReduction:
    for (const auto &fn : module.functions) strength_reduction(*fn, &context);
    break;
  case Pass::TailRecursionElimination:
    for (const auto &fn : module.functions) eliminate_tail_recursion(*fn, module.layout, &context);
    break;
  case Pass::PlaceBlocks:
    for (const auto &fn : module.functions) place_blocks(*fn);
    break;
  default: throw std::logic_error(fmt::format("validated SSA pass {} has no implementation", pass_name(pass)));
  }
}

void verify_after_pass(const Module &module, Pass pass, IlForm form) {
  for (const auto &fn : module.functions) {
    require_no_errors(pass, module, *fn, verify(*fn, module));
    if (form == IlForm::SSA) require_no_errors(pass, module, *fn, verify_ssa(*fn, module));
    else if (form == IlForm::TAC) require_no_errors(pass, module, *fn, verify_tac(*fn, module));
  }
}

// Returns each function's analyses preserved by the pass. The map is empty if the pass preserves none.
std::unordered_map<const Function *, FunctionAnalyses> compute_preserved_analyses(const Module &module, Pass pass) {
  std::unordered_map<const Function *, FunctionAnalyses> analyses;
  const auto preserved = preserved_analyses(pass);
  if (preserved.none()) return analyses;
  for (const auto &fn : module.functions) analyses.emplace(fn.get(), compute_analyses(*fn, preserved));
  return analyses;
}

// Throws std::logic_error if a pass modified an analysis result that it ought to preserve.
void verify_preserved_analyses(const Module &module, Pass pass,
                               const std::unordered_map<const Function *, FunctionAnalyses> &before) {
  const auto preserved = preserved_analyses(pass);
  for (const auto &fn : module.functions) {
    const auto found = before.find(fn.get());
    if (found == before.end()) continue;
    const auto changed = find_changed_analyses(found->second, compute_analyses(*fn, preserved));
    if (changed.none()) continue;
    const auto first = static_cast<Analysis>(std::countr_zero(changed.to_ulong()));
    throw std::logic_error(fmt::format("@{}: {} not preserved (after {})",
                                       module.names.text(fn->name), analysis_name(first), pass_name(pass)));
  }
}

bool reads_undef(const Function &fn) {
  bool ret = false;
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins) for_each_operand(fn, ins, [&](Ref arg) { ret |= arg == undef; });
    for_each_operand(block->jump, [&](Ref arg) { ret |= arg == undef; });
    for (const BlockCall &target : block->jump.successors()) ret |= std::ranges::contains(target.args, undef);
  }
  return ret;
}

// Returns the functions that do not read undef, or none if the pass may introduce it.
std::unordered_set<const Function *> find_functions_without_undef(const Module &module, Pass pass) {
  std::unordered_set<const Function *> ret;
  if (may_introduce_undef(pass)) return ret;
  for (const auto &fn : module.functions)
    if (!reads_undef(*fn)) ret.insert(fn.get());
  return ret;
}

// Throws std::logic_error if the pass added undef to any of the given functions.
void verify_no_undef(const Module &module, Pass pass, const std::unordered_set<const Function *> &without_undef) {
  for (const auto &fn : module.functions)
    if (without_undef.contains(fn.get()) && reads_undef(*fn))
      throw std::logic_error(
          fmt::format("@{}: undef introduced (after {})", module.names.text(fn->name), pass_name(pass)));
}

void capture_text(observe::PassRun &run, const Module &module, const PassSnapshotOptions &options,
                  const support::SourceFileTable &sources,
                  std::unordered_map<std::string_view, std::string_view> &previous) {
  const bool keep_snapshot = options.captures_pass_snapshot(run.pass);
  if (!keep_snapshot && options.capture != PassCaptureMode::ChangedFunctions) return;
  if (keep_snapshot && options.functions.empty()) run.text = module_preamble(module);
  std::unordered_map<std::string_view, std::string_view> current;
  for (std::size_t i = 0; i < run.functions.size(); ++i) {
    auto &record = run.functions[i];
    if (!options.selects(record.name)) continue;
    auto text = to_string(*module.functions[i], module, sources);
    if (keep_snapshot) {
      record.text = std::move(text);
      continue;
    }
    const auto before = previous.find(record.name);
    const bool differs = before == previous.end() || before->second != text;
    record.changed = run.pass != Pass::Input && differs;
    if (differs) record.text = std::move(text);
    current.emplace(record.name, record.text ? std::string_view(*record.text) : before->second);
  }
  previous = std::move(current);
}

} // namespace

bool PassSnapshotOptions::captures_pass_snapshot(Pass pass) const {
  return pass != Pass::Input &&
         (capture == PassCaptureMode::EveryPass ||
          (capture == PassCaptureMode::SelectedPasses && std::ranges::contains(after, pass)));
}

bool PassSnapshotOptions::selects(std::string_view function) const {
  return functions.empty() || std::ranges::any_of(functions, [function](const auto &name) { return name == function; });
}

std::string_view counter_name(Pass pass, u32 index) noexcept {
  if (index < first_pass_counter) return il_counter_name(index);
  switch (pass) {
  case Pass::BuildSSA: return pass_counter_name(build_ssa_counter_names, index);
  case Pass::CoalesceStackSlots: return pass_counter_name(coalesce_stack_slots_counter_names, index);
  case Pass::EliminateRedundantLoads: return pass_counter_name(redundant_loads_counter_names, index);
  case Pass::ExpandWideIntegers: return pass_counter_name(wide_integer_counter_names, index);
  case Pass::GlobalCodeMotion: return pass_counter_name(global_code_motion_counter_names, index);
  case Pass::GlobalValueNumbering: return pass_counter_name(global_value_numbering_counter_names, index);
  case Pass::Inline: return pass_counter_name(inline_counter_names, index);
  case Pass::Promote: return pass_counter_name(promote_counter_names, index);
  case Pass::ScalarReplacementOfAggregates: return pass_counter_name(sroa_counter_names, index);
  case Pass::SimplifyCFG: return pass_counter_name(simplify_cfg_counter_names, index);
  case Pass::StrengthReduction: return pass_counter_name(strength_reduction_counter_names, index);
  case Pass::TailRecursionElimination: return pass_counter_name(tail_recursion_counter_names, index);
  default: return {};
  }
}

void run_passes(Module &module, std::span<const Pass> passes, observe::PassLog &log, PassContext &context,
                const PassRunOptions &options) {
  const auto *snapshots = options.snapshots;
  const auto forms = check_pass_pipeline(passes, log);
  // Each run owns its function vector, whose storage survives relocation of the run.
  std::unordered_map<std::string_view, std::string_view> previous;
  if (snapshots && snapshots->capture == PassCaptureMode::ChangedFunctions && !log.runs.empty()) {
    auto &functions = log.runs.back().functions;
    for (std::size_t i = 0; i < functions.size(); ++i) {
      auto &record = functions[i];
      if (!snapshots->selects(record.name)) continue;
      if (!record.text) record.text = to_string(*module.functions[i], module, context.sources());
      previous.emplace(record.name, *record.text);
    }
  }
  const auto record = [&](Pass pass) {
    record_run(log, pass, module);
    if (snapshots) capture_text(log.runs.back(), module, *snapshots, context.sources(), previous);
  };
  if (log.runs.empty()) record(Pass::Input);
  for (std::size_t i = 0; i < passes.size(); ++i) {
    const auto pass = passes[i];
    std::chrono::nanoseconds duration;
    context.start_pass(pass);
    try {
      const auto preserved = options.verify_analyses ? compute_preserved_analyses(module, pass)
                                                     : std::unordered_map<const Function *, FunctionAnalyses>{};
      const auto without_undef = find_functions_without_undef(module, pass);
      const auto start = std::chrono::steady_clock::now();
      run_pass(module, pass, context);
      duration = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
      verify_after_pass(module, pass, forms[i]);
      verify_no_undef(module, pass, without_undef);
      if (options.verify_analyses) verify_preserved_analyses(module, pass, preserved);
    } catch (...) {
      if (options.on_failure) options.on_failure(passes.first(i + 1));
      throw;
    }
    record(pass);
    context.finish_pass(log.runs.back(), module);
    log.runs.back().duration = duration;
  }
}

} // namespace pepp::tc::ssa
