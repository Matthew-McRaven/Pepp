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
#include "core/compile/ir_tac/pass_manager.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/ir_tac/transforms/build_ssa.hpp"
#include "core/compile/ir_tac/transforms/destruct_ssa.hpp"
#include "core/compile/ir_tac/transforms/eliminate_redundant_loads.hpp"
#include "core/compile/ir_tac/transforms/expand_libcalls.hpp"
#include "core/compile/ir_tac/transforms/global_code_motion.hpp"
#include "core/compile/ir_tac/transforms/global_value_numbering.hpp"
#include "core/compile/ir_tac/transforms/inline_functions.hpp"
#include "core/compile/ir_tac/transforms/lower_switches.hpp"
#include "core/compile/ir_tac/transforms/place_blocks.hpp"
#include "core/compile/ir_tac/transforms/promote.hpp"
#include "core/compile/ir_tac/transforms/simplify_cfg.hpp"
#include "core/compile/ir_tac/transforms/simplify_jumps.hpp"
#include "core/compile/ir_tac/transforms/sink_addresses.hpp"
#include "core/compile/ir_tac/transforms/sroa.hpp"
#include "core/compile/ir_tac/transforms/strength_reduction.hpp"
#include "core/compile/ir_tac/transforms/tail_recursion_elimination.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/langs/tac/printer.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {
namespace {

void require_no_errors(Pass pass, const Module &module, const Function &fn, std::span<const VerifierError> errors) {
  if (errors.empty()) return;
  const auto &error = errors.front();
  const auto *block = block_of(error.subject);
  const auto block_name = block ? fmt::format(" ^{}", module.names.text(block->name)) : std::string{};
  throw std::logic_error(fmt::format("@{}{}: {} (after {})", module.names.text(fn.name), block_name,
                                     to_string(error.code, error.argument), to_string(pass)));
}

template <void (*f)(Function &)> void run_on_functions(Module &module, PassContext &) {
  for (const auto &fn : module.functions) f(*fn);
}

template <void (*f)(Function &, const Module &, PassContext &)>
void run_on_functions(Module &module, PassContext &context) {
  for (const auto &fn : module.functions) f(*fn, module, context);
}

constexpr auto form_count = std::to_underlying(TACForm::Count);

// Returns a mask with the bit of each form set.
constexpr u32 mask(std::initializer_list<TACForm> forms) {
  u32 bits = 0;
  for (const auto form : forms) bits |= 1u << std::to_underlying(form);
  return bits;
}

constexpr auto non_ssa_or_ssa = mask({TACForm::NonSSA, TACForm::SSA});

struct PassInfo {
  Pass pass;
  // The mask() of the accepted forms, or 0 for a pass that cannot be scheduled.
  u32 inputs = 0;
  // If empty, the pass keeps the input form.
  std::optional<TACForm> output = {};
  void (*run)(Module &, PassContext &) = nullptr;
  std::span<const std::string_view> counter_names = {};
  std::span<const remarks::RemarkInfo> remark_infos = {};
  // If false, PassRunOptions::verify_each rejects the pass for adding undef operands to a function.
  bool adds_undef_uses = false;
};

constexpr std::array pass_infos{
    PassInfo{.pass = Pass::Input},
    PassInfo{.pass = Pass::BuildSSA,
             .inputs = non_ssa_or_ssa,
             .output = TACForm::SSA,
             .run = run_on_functions<build_ssa>,
             .counter_names = build_ssa_counter_names},
    PassInfo{.pass = Pass::DestructSSA,
             .inputs = mask({TACForm::SSA}),
             .output = TACForm::OutOfSSA,
             .run = run_on_functions<destruct_ssa>},
    PassInfo{.pass = Pass::EliminateRedundantLoads,
             .inputs = mask({TACForm::SSA}),
             .run = eliminate_redundant_loads,
             .counter_names = eliminate_redundant_loads_counter_names,
             // Each load of a stored undef becomes a copy of undef.
             .adds_undef_uses = true},
    PassInfo{.pass = Pass::ExpandLibcalls,
             .inputs = non_ssa_or_ssa,
             .run = [](Module &module, PassContext &) { expand_libcalls(module); }},
    PassInfo{.pass = Pass::GlobalCodeMotion,
             .inputs = mask({TACForm::SSA, TACForm::NonStrictSSA}),
             .output = TACForm::SSA,
             .run = run_on_functions<global_code_motion>,
             .counter_names = global_code_motion_counter_names},
    PassInfo{.pass = Pass::GlobalValueNumbering,
             .inputs = mask({TACForm::SSA}),
             .output = TACForm::NonStrictSSA,
             .run = run_on_functions<global_value_numbering>,
             .counter_names = global_value_numbering_counter_names},
    PassInfo{.pass = Pass::InlineFunctions,
             .inputs = non_ssa_or_ssa,
             .run = inline_functions,
             .counter_names = inline_functions_counter_names,
             .remark_infos = inline_functions_remark_infos,
             // Each inlined call repeats the callee's undef operands.
             .adds_undef_uses = true},
    PassInfo{.pass = Pass::LowerSwitches, .inputs = mask({TACForm::SSA}), .run = run_on_functions<lower_switches>},
    PassInfo{.pass = Pass::PlaceBlocks, .inputs = mask({TACForm::OutOfSSA}), .run = run_on_functions<place_blocks>},
    PassInfo{.pass = Pass::Promote,
             .inputs = non_ssa_or_ssa,
             .run = run_on_functions<promote>,
             .counter_names = promote_counter_names,
             .remark_infos = promote_remark_infos,
             // A load on a path with no earlier store reads undef.
             .adds_undef_uses = true},
    PassInfo{.pass = Pass::SROA,
             .inputs = non_ssa_or_ssa,
             .run = run_on_functions<sroa>,
             .counter_names = sroa_counter_names,
             // Splitting a blit repeats its undef address in every access.
             .adds_undef_uses = true},
    PassInfo{.pass = Pass::SimplifyCFG,
             .inputs = mask({TACForm::SSA, TACForm::NonStrictSSA}),
             .run = run_on_functions<simplify_cfg>,
             .counter_names = simplify_cfg_counter_names},
    PassInfo{.pass = Pass::SimplifyJumps, .inputs = mask({TACForm::OutOfSSA}), .run = run_on_functions<simplify_jumps>},
    PassInfo{.pass = Pass::SinkAddresses, .inputs = mask({TACForm::SSA}), .run = run_on_functions<sink_addresses>},
    PassInfo{.pass = Pass::StrengthReduction,
             .inputs = mask({TACForm::SSA}),
             .run = run_on_functions<strength_reduction>,
             .counter_names = strength_reduction_counter_names},
    PassInfo{.pass = Pass::TailRecursionElimination,
             .inputs = mask({TACForm::SSA}),
             .run = run_on_functions<tail_recursion_elimination>,
             .counter_names = tail_recursion_elimination_counter_names},
};
static_assert(bits::in_enum_order(pass_infos, &PassInfo::pass));
static_assert(pass_infos.size() == std::to_underlying(Pass::Count));
static_assert(std::ranges::none_of(std::span(pass_infos).subspan(1),
                                   [](const auto &info) { return info.inputs == 0; }));

const PassInfo *find_pass_info(Pass pass) noexcept {
  const auto index = static_cast<std::size_t>(pass);
  return index < pass_infos.size() ? &pass_infos[index] : nullptr;
}

[[noreturn]] void reject_form(const PassInfo &info, std::size_t run_index, TACForm form) {
  std::vector<std::string_view> names;
  for (std::size_t i = 0; i < form_count; ++i) {
    const auto candidate = static_cast<TACForm>(i);
    if (info.inputs & mask({candidate})) names.push_back(to_string(candidate));
  }
  throw std::invalid_argument(fmt::format("run {} ({}): expected {}, got {}", run_index, to_string(info.pass),
                                          fmt::join(names, " or "), to_string(form)));
}

// Returns the output form of the pass.
TACForm check_pass(TACForm form, Pass pass, std::size_t run_index) {
  const auto *info = find_pass_info(pass);
  if (!info || info->inputs == 0)
    throw std::invalid_argument(fmt::format("run {} ({}): cannot schedule this pass", run_index, to_string(pass)));

  if (!(info->inputs & mask({form}))) reject_form(*info, run_index, form);
  return info->output.value_or(form);
}

void verify_after_pass(const Module &module, Pass pass) {
  for (const auto &fn : module.functions) {
    require_no_errors(pass, module, *fn, verify(*fn, module));
    require_no_errors(pass, module, *fn, verify_form(*fn, module));
  }
}

// Returns the number of undef operands in each function, or an empty map if the pass is exempt.
std::unordered_map<const Function *, u64> count_undef_uses_by_function(const Module &module, const PassInfo &info) {
  std::unordered_map<const Function *, u64> ret;
  if (info.adds_undef_uses) return ret;
  for (const auto &fn : module.functions) ret.emplace(fn.get(), count_undef_uses(*fn));
  return ret;
}

// Throws std::logic_error if a function in the map has more undef operands than before the pass.
void verify_undef_uses(const Module &module, Pass pass, const std::unordered_map<const Function *, u64> &before) {
  for (const auto &fn : module.functions) {
    const auto found = before.find(fn.get());
    if (found == before.end()) continue;
    const u64 after = count_undef_uses(*fn);
    if (after > found->second)
      throw std::logic_error(fmt::format("@{}: undef uses rose from {} to {} (after {})", module.names.text(fn->name),
                                         found->second, after, to_string(pass)));
  }
}

// Compares every function for FunctionRecord::changed, but stores texts only for the selected functions.
void record_text(remarks::PassRun &run, const Module &module, const PrintIROptions &options, bool compares_text,
                 const support::SourceFileTable &sources, std::unordered_map<std::string, std::string> &previous_text) {
  const bool prints_run = options.should_print_after_pass(run.pass);
  const bool prints_changes = options.mode == PrintIRMode::ChangedFunctions;
  if (!prints_run && !compares_text) return;
  if (prints_run && options.functions.empty()) run.text = module_preamble(module);
  std::unordered_map<std::string, std::string> current;
  for (std::size_t i = 0; i < run.functions.size(); ++i) {
    auto &record = run.functions[i];
    const bool selected = options.is_function_in_print_list(record.name);
    if (!selected && !compares_text) continue;
    auto text = to_string(*module.functions[i], module, sources);
    if (compares_text && run.pass != Pass::Input) {
      const auto before = previous_text.find(record.name);
      record.changed = before == previous_text.end() || before->second != text;
    }
    if (selected && (prints_run || (prints_changes && (record.changed || run.pass == Pass::Input)))) record.text = text;
    if (compares_text) current.emplace(record.name, std::move(text));
  }
  previous_text = std::move(current);
}

} // namespace

bool PrintIROptions::should_print_after_pass(Pass pass) const {
  return pass != Pass::Input && (mode == PrintIRMode::EveryPass ||
                                 (mode == PrintIRMode::SelectedPasses && std::ranges::contains(after, pass)));
}

bool PrintIROptions::is_function_in_print_list(std::string_view function) const {
  return functions.empty() || std::ranges::any_of(functions, [function](const auto &name) { return name == function; });
}

std::string_view counter_name(Pass pass, u32 index) noexcept {
  if (index < first_pass_counter) return tac_counter_name(index);
  const auto *info = find_pass_info(pass);
  return info ? pass_counter_name(info->counter_names, index) : std::string_view{};
}

const remarks::RemarkInfo &remark_info(Pass pass, u32 name) {
  const auto *info = find_pass_info(pass);
  if (!info || name >= info->remark_infos.size())
    throw std::logic_error(fmt::format("remark_info: {} has no remark {}", to_string(pass), name));
  return info->remark_infos[name];
}

std::vector<TACForm> check_pass_pipeline(std::span<const Pass> passes, TACForm input_form) {
  if (static_cast<std::size_t>(input_form) >= form_count) throw std::invalid_argument("unknown input IL form");
  std::vector<TACForm> forms;
  forms.reserve(passes.size());
  for (std::size_t i = 0; i < passes.size(); ++i) {
    input_form = check_pass(input_form, passes[i], i + 1);
    forms.push_back(input_form);
  }
  return forms;
}

void run_passes(Module &module, std::span<const Pass> passes, remarks::PassLog &log, PassContext &context,
                const PassRunOptions &options) {
  const auto print_ir = options.print_ir ? *options.print_ir : PrintIROptions{};
  const bool compares_text = options.records_tac || print_ir.mode == PrintIRMode::ChangedFunctions;
  const auto forms = check_pass_pipeline(passes, module.form);
  // Keyed by name, since a pass may delete functions.
  std::unordered_map<std::string, std::string> previous_text;
  if (compares_text && !log.runs.empty())
    for (const auto &fn : module.functions)
      previous_text.emplace(module.names.text(fn->name), to_string(*fn, module, context.sources()));
  const auto record = [&](Pass pass) {
    record_run(log, pass, module);
    if (options.records_tac) count_run(log.runs.back(), module);
    record_text(log.runs.back(), module, print_ir, compares_text, context.sources(), previous_text);
  };
  if (log.runs.empty()) record(Pass::Input);
  for (std::size_t i = 0; i < passes.size(); ++i) {
    const auto pass = passes[i];
    const PassInfo &info = *find_pass_info(pass);
    std::chrono::nanoseconds duration;
    context.start_pass(pass);
    try {
      std::unordered_map<const Function *, u64> undef_uses;
      if (options.verify_each) undef_uses = count_undef_uses_by_function(module, info);
      const auto start = std::chrono::steady_clock::now();
      info.run(module, context);
      duration = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
      module.form = forms[i];
      if (options.verify_each || i + 1 == passes.size()) verify_after_pass(module, pass);
      verify_undef_uses(module, pass, undef_uses);
    } catch (...) {
      if (options.on_failure) options.on_failure(passes.first(i + 1));
      throw;
    }
    record(pass);
    context.finish_pass(log.runs.back(), module);
    log.runs.back().duration = duration;
  }
}

} // namespace pepp::tc::tac
