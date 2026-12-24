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
#include <array>
#include <chrono>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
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
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/math/bitmanip/enums.hpp"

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

template <void (*f)(Function &)> void run_on_functions(Module &module, PassContext &) {
  for (const auto &fn : module.functions) f(*fn);
}

template <void (*f)(Function &, const Module &, PassContext &)>
void run_on_functions(Module &module, PassContext &context) {
  for (const auto &fn : module.functions) f(*fn, module, context);
}

// Throws std::runtime_error for the first error returned by the pass.
template <Pass pass, std::vector<VerifierError> (*f)(Function &, const Module &, PassContext &)>
void run_on_functions(Module &module, PassContext &context) {
  for (const auto &fn : module.functions)
    require_no_errors<std::runtime_error>(pass, module, *fn, f(*fn, module, context));
}

constexpr auto form_count = std::to_underlying(IlForm::Count);

// Returns a mask with the bit of each form set.
constexpr u32 mask(std::initializer_list<IlForm> forms) {
  u32 bits = 0;
  for (const auto form : forms) bits |= 1u << std::to_underlying(form);
  return bits;
}

struct FormTransition {
  u32 inputs = 0;
  // An empty output preserves the input form.
  std::optional<IlForm> output;
};

constexpr auto general_or_ssa = mask({IlForm::General, IlForm::SSA});
constexpr std::array preserving{FormTransition{general_or_ssa, std::nullopt}};
constexpr std::array preserving_with_tac{
    FormTransition{mask({IlForm::General, IlForm::SSA, IlForm::TAC}), std::nullopt}};
constexpr std::array builds_ssa{FormTransition{general_or_ssa, IlForm::SSA}};
constexpr std::array builds_tac{FormTransition{mask({IlForm::SSA}), IlForm::TAC}};
constexpr std::array general_output{FormTransition{general_or_ssa, IlForm::General}};
constexpr std::array requires_ssa{FormTransition{mask({IlForm::SSA}), std::nullopt}};
constexpr std::array requires_tac{FormTransition{mask({IlForm::TAC}), std::nullopt}};
constexpr std::array breaks_dominance{FormTransition{mask({IlForm::SSA}), IlForm::SSADominanceBroken}};
constexpr std::array repairs_dominance{FormTransition{mask({IlForm::SSA, IlForm::SSADominanceBroken}), IlForm::SSA}};
constexpr std::array preserves_ssa_form{FormTransition{mask({IlForm::SSA, IlForm::SSADominanceBroken}), std::nullopt}};

struct PassInfo {
  Pass pass;
  // Empty for a pass that cannot be scheduled.
  std::span<const FormTransition> forms = {};
  void (*run)(Module &, PassContext &) = nullptr;
  std::span<const std::string_view> counter_names = {};
  // If false, run_passes() rejects the pass for adding undef to a function that had none.
  bool introduces_undef = false;
};

constexpr std::array pass_infos{
    PassInfo{.pass = Pass::Input},
    PassInfo{.pass = Pass::BuildSSA,
             .forms = builds_ssa,
             .run = run_on_functions<Pass::BuildSSA, build_ssa>,
             .counter_names = build_ssa_counter_names},
    PassInfo{.pass = Pass::BuildTAC, .forms = builds_tac, .run = run_on_functions<build_tac>},
    PassInfo{.pass = Pass::CoalesceStackSlots,
             .forms = requires_ssa,
             .run = run_on_functions<coalesce_stack_slots>,
             .counter_names = coalesce_stack_slots_counter_names},
    PassInfo{.pass = Pass::EliminateRedundantLoads,
             .forms = requires_ssa,
             .run = eliminate_redundant_loads,
             .counter_names = redundant_loads_counter_names},
    PassInfo{.pass = Pass::ExpandLibcalls,
             .forms = preserving,
             .run = [](Module &module, PassContext &) { expand_libcalls(module); }},
    PassInfo{.pass = Pass::GlobalCodeMotion,
             .forms = repairs_dominance,
             .run = run_on_functions<global_code_motion>,
             .counter_names = global_code_motion_counter_names},
    PassInfo{.pass = Pass::GlobalValueNumbering,
             .forms = breaks_dominance,
             .run = run_on_functions<global_value_numbering>,
             .counter_names = global_value_numbering_counter_names},
    PassInfo{.pass = Pass::Inline,
             .forms = preserving,
             .run = inline_functions,
             .counter_names = inline_counter_names,
             .introduces_undef = true},
    PassInfo{.pass = Pass::LowerSwitches, .forms = requires_tac, .run = run_on_functions<lower_switches>},
    PassInfo{.pass = Pass::PlaceBlocks, .forms = requires_tac, .run = run_on_functions<place_blocks>},
    PassInfo{.pass = Pass::Promote,
             .forms = general_output,
             .run = run_on_functions<Pass::Promote, promote>,
             .counter_names = promote_counter_names,
             .introduces_undef = true},
    PassInfo{.pass = Pass::RemoveUnreachableBlocks,
             .forms = preserving_with_tac,
             .run = run_on_functions<remove_unreachable_blocks>},
    PassInfo{.pass = Pass::ScalarReplacementOfAggregates,
             .forms = preserving,
             .run = run_on_functions<sroa>,
             .counter_names = sroa_counter_names,
             .introduces_undef = true},
    PassInfo{.pass = Pass::SimplifyCFG,
             .forms = preserves_ssa_form,
             .run = run_on_functions<simplify_cfg>,
             .counter_names = simplify_cfg_counter_names},
    PassInfo{.pass = Pass::SimplifyJumps, .forms = requires_tac, .run = run_on_functions<simplify_jumps>},
    PassInfo{.pass = Pass::StrengthReduction,
             .forms = preserving,
             .run = run_on_functions<strength_reduction>,
             .counter_names = strength_reduction_counter_names},
    PassInfo{.pass = Pass::TailRecursionElimination,
             .forms = requires_ssa,
             .run = run_on_functions<eliminate_tail_recursion>,
             .counter_names = tail_recursion_counter_names},
};
static_assert(bits::in_enum_order(pass_infos, &PassInfo::pass));
static_assert(pass_infos.size() == std::to_underlying(Pass::Count));
static_assert(std::ranges::none_of(std::span(pass_infos).subspan(1),
                                   [](const auto &info) { return info.forms.empty(); }));

const PassInfo *find_pass_info(Pass pass) noexcept {
  const auto index = static_cast<std::size_t>(pass);
  return index < pass_infos.size() ? &pass_infos[index] : nullptr;
}

[[noreturn]] void reject_form(Pass pass, std::size_t run_index, IlForm form,
                              std::span<const FormTransition> transitions) {
  u32 accepted = 0;
  for (const auto &transition : transitions) accepted |= transition.inputs;
  std::vector<std::string_view> names;
  for (std::size_t i = 0; i < form_count; ++i) {
    const auto candidate = static_cast<IlForm>(i);
    if (accepted & mask({candidate})) names.push_back(il_form_name(candidate));
  }
  throw std::invalid_argument(fmt::format("run {} ({}): expected {}, got {}", run_index, pass_name(pass),
                                          fmt::join(names, " or "), il_form_name(form)));
}

// Returns the output form of the pass.
IlForm check_pass(IlForm form, Pass pass, std::size_t run_index) {
  const auto *info = find_pass_info(pass);
  if (!info || info->forms.empty())
    throw std::invalid_argument(fmt::format("run {} ({}): cannot schedule this pass", run_index, pass_name(pass)));

  const auto transition =
      std::ranges::find_if(info->forms, [&](const FormTransition &row) { return (row.inputs & mask({form})) != 0; });
  if (transition == info->forms.end()) reject_form(pass, run_index, form, info->forms);
  return transition->output.value_or(form);
}

void verify_after_pass(const Module &module, Pass pass) {
  for (const auto &fn : module.functions) {
    require_no_errors(pass, module, *fn, verify(*fn, module));
    require_no_errors(pass, module, *fn, verify_form(*fn, module));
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
std::unordered_set<const Function *> find_functions_without_undef(const Module &module, const PassInfo &info) {
  std::unordered_set<const Function *> ret;
  if (info.introduces_undef) return ret;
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

// Compares every function for FunctionRecord::changed, but stores texts only for the selected functions.
void capture_text(observe::PassRun &run, const Module &module, const PassSnapshotOptions &options, bool compares_text,
                  const support::SourceFileTable &sources,
                  std::unordered_map<std::string, std::string> &previous_text) {
  const bool keep_snapshot = options.captures_pass_snapshot(run.pass);
  const bool keep_changed_text = options.capture == PassCaptureMode::ChangedFunctions;
  if (!keep_snapshot && !compares_text) return;
  if (keep_snapshot && options.functions.empty()) run.text = module_preamble(module);
  std::unordered_map<std::string, std::string> current;
  for (std::size_t i = 0; i < run.functions.size(); ++i) {
    auto &record = run.functions[i];
    const bool selected = options.selects(record.name);
    if (!selected && !compares_text) continue;
    auto text = to_string(*module.functions[i], module, sources);
    if (compares_text && run.pass != Pass::Input) {
      const auto before = previous_text.find(record.name);
      record.changed = before == previous_text.end() || before->second != text;
    }
    if (selected && (keep_snapshot || (keep_changed_text && (record.changed || run.pass == Pass::Input))))
      record.text = text;
    if (compares_text) current.emplace(record.name, std::move(text));
  }
  previous_text = std::move(current);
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
  const auto *info = find_pass_info(pass);
  return info ? pass_counter_name(info->counter_names, index) : std::string_view{};
}

std::vector<IlForm> check_pass_pipeline(std::span<const Pass> passes, IlForm input_form) {
  if (static_cast<std::size_t>(input_form) >= form_count) throw std::invalid_argument("unknown input IL form");
  std::vector<IlForm> forms;
  forms.reserve(passes.size());
  for (std::size_t i = 0; i < passes.size(); ++i) {
    input_form = check_pass(input_form, passes[i], i + 1);
    forms.push_back(input_form);
  }
  return forms;
}

void run_passes(Module &module, std::span<const Pass> passes, observe::PassLog &log, PassContext &context,
                const PassRunOptions &options) {
  const auto snapshots = options.snapshots ? *options.snapshots : PassSnapshotOptions{};
  const bool compares_text = options.records_il || snapshots.capture == PassCaptureMode::ChangedFunctions;
  const auto forms = check_pass_pipeline(passes, module.form);
  // Keyed by name, since a pass may delete functions.
  std::unordered_map<std::string, std::string> previous_text;
  if (compares_text && !log.runs.empty())
    for (const auto &fn : module.functions)
      previous_text.emplace(module.names.text(fn->name), to_string(*fn, module, context.sources()));
  const auto record = [&](Pass pass) {
    record_run(log, pass, module);
    if (options.records_il) count_run(log.runs.back(), module);
    capture_text(log.runs.back(), module, snapshots, compares_text, context.sources(), previous_text);
  };
  if (log.runs.empty()) record(Pass::Input);
  for (std::size_t i = 0; i < passes.size(); ++i) {
    const auto pass = passes[i];
    const PassInfo &info = *find_pass_info(pass);
    std::chrono::nanoseconds duration;
    context.start_pass(pass);
    try {
      const auto without_undef = find_functions_without_undef(module, info);
      const auto start = std::chrono::steady_clock::now();
      info.run(module, context);
      duration = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
      module.form = forms[i];
      verify_after_pass(module, pass);
      verify_no_undef(module, pass, without_undef);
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
