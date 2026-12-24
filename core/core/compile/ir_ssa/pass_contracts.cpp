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
#include "core/compile/ir_ssa/pass_contracts.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include "core/compile/observe/pass_log.hpp"

namespace pepp::tc::ssa {
namespace {

constexpr auto pass_count = std::to_underlying(Pass::Count);
constexpr auto form_count = std::to_underlying(IlForm::Count);

template <typename Enum> auto mask(std::initializer_list<Enum> values) {
  std::bitset<std::to_underlying(Enum::Count)> bits;
  for (const auto value : values) bits.set(std::to_underlying(value));
  return bits;
}

struct FormTransition {
  std::bitset<form_count> inputs;
  // An empty output preserves the input form.
  std::optional<IlForm> output;
};

struct PassContract {
  std::span<const FormTransition> forms;
  std::bitset<pass_count> predecessors;
  std::bitset<analysis_count> preserved;
  // If false, run_passes() rejects the pass for adding undef to a function that had none.
  bool introduces_undef = false;
};

constexpr std::array<std::string_view, form_count> form_names{"general IL", "SSA", "SSA requiring dominance repair",
                                                              "TAC"};

const auto general_or_ssa = mask({IlForm::General, IlForm::SSA});
const std::array preserving{FormTransition{general_or_ssa, std::nullopt}};
const std::array preserving_with_tac{FormTransition{mask({IlForm::General, IlForm::SSA, IlForm::TAC}), std::nullopt}};
const std::array builds_ssa{FormTransition{general_or_ssa, IlForm::SSA}};
const std::array builds_tac{FormTransition{general_or_ssa, IlForm::TAC}};
const std::array general_output{FormTransition{general_or_ssa, IlForm::General}};
const std::array requires_ssa{FormTransition{mask({IlForm::SSA}), std::nullopt}};
const std::array requires_tac{FormTransition{mask({IlForm::TAC}), std::nullopt}};
const std::array breaks_dominance{FormTransition{mask({IlForm::SSA}), IlForm::SSADominanceBroken}};
const std::array repairs_dominance{
    FormTransition{mask({IlForm::SSA, IlForm::SSADominanceBroken}), IlForm::SSA}};
const std::array preserves_ssa_form{
    FormTransition{mask({IlForm::SSA, IlForm::SSADominanceBroken}), std::nullopt}};

// The analyses unaffected by rewriting instructions without changing a block or jump target.
const auto cfg_analyses =
    mask({Analysis::ControlFlowGraph, Analysis::DominatorTree, Analysis::DominanceFrontier, Analysis::LoopInfo});

const auto contracts = [] {
  std::array<PassContract, pass_count> rows;
  const auto impossible = mask({Pass::Impossible});
  rows.fill(PassContract{{}, impossible});
  rows[std::to_underlying(Pass::BuildSSA)] = {builds_ssa, {}};
  rows[std::to_underlying(Pass::BuildTAC)] = {builds_tac, {}};
  rows[std::to_underlying(Pass::CoalesceStackSlots)] = {requires_ssa, {}, cfg_analyses};
  rows[std::to_underlying(Pass::DeadCodeElimination)] = {requires_ssa, impossible};
  rows[std::to_underlying(Pass::EliminateRedundantLoads)] = {requires_ssa, {}, cfg_analyses};
  rows[std::to_underlying(Pass::ExpandLibcalls)] = {preserving, {}, cfg_analyses};
  rows[std::to_underlying(Pass::ExpandWideIntegers)] = {general_output, mask({Pass::ExpandLibcalls}), cfg_analyses};
  rows[std::to_underlying(Pass::GlobalCodeMotion)] = {repairs_dominance, {}};
  rows[std::to_underlying(Pass::GlobalValueNumbering)] = {breaks_dominance, {}};
  rows[std::to_underlying(Pass::Inline)] = {
      .forms = preserving, .predecessors = {}, .preserved = {}, .introduces_undef = true};
  rows[std::to_underlying(Pass::LowerSwitches)] = {requires_tac, {}};
  rows[std::to_underlying(Pass::PlaceBlocks)] = {requires_tac, {}};
  rows[std::to_underlying(Pass::Promote)] = {
      .forms = general_output, .predecessors = {}, .preserved = cfg_analyses, .introduces_undef = true};
  rows[std::to_underlying(Pass::RemoveUnreachableBlocks)] = {preserving_with_tac, {}};
  rows[std::to_underlying(Pass::ScalarReplacementOfAggregates)] = {
      .forms = preserving, .predecessors = {}, .preserved = cfg_analyses, .introduces_undef = true};
  rows[std::to_underlying(Pass::SimplifyCFG)] = {preserves_ssa_form, {}};
  rows[std::to_underlying(Pass::SimplifyJumps)] = {requires_tac, {}};
  rows[std::to_underlying(Pass::StrengthReduction)] = {preserving, {}, cfg_analyses};
  rows[std::to_underlying(Pass::TailRecursionElimination)] = {requires_ssa, {}};
  return rows;
}();

struct PipelineState {
  IlForm form;
  std::bitset<pass_count> seen;
};

[[noreturn]] void reject_form(Pass pass, std::size_t run_index, IlForm form,
                              std::span<const FormTransition> transitions) {
  std::bitset<form_count> accepted;
  for (const auto &transition : transitions) accepted |= transition.inputs;
  std::vector<std::string_view> names;
  for (std::size_t i = 0; i < form_names.size(); ++i)
    if (accepted.test(i)) names.push_back(form_names[i]);
  throw std::invalid_argument(fmt::format("run {} ({}): expected {}, got {}", run_index, pass_name(pass),
                                          fmt::join(names, " or "), form_names[std::to_underlying(form)]));
}

void check_pass(PipelineState &state, Pass pass, std::size_t run_index) {
  const auto index = static_cast<std::size_t>(pass);
  if (index >= contracts.size() || pass == Pass::Input || pass == Pass::Impossible)
    throw std::invalid_argument(fmt::format("run {} ({}): cannot schedule this pass", run_index, pass_name(pass)));

  const auto &contract = contracts[index];
  const auto missing = contract.predecessors & ~state.seen;
  if (missing.test(std::to_underlying(Pass::Impossible)))
    throw std::invalid_argument(fmt::format("run {} ({}): pass is unimplemented", run_index, pass_name(pass)));
  for (std::size_t i = 0; i < missing.size(); ++i)
    if (missing.test(i))
      throw std::invalid_argument(fmt::format("run {} ({}): requires {} to run first", run_index, pass_name(pass),
                                              pass_name(static_cast<Pass>(i))));

  const auto transition = std::ranges::find_if(contract.forms, [&](const FormTransition &row) {
    return row.inputs.test(std::to_underlying(state.form));
  });
  if (transition == contract.forms.end()) reject_form(pass, run_index, state.form, contract.forms);
  if (transition->output) state.form = *transition->output;
  state.seen.set(index);
}

} // namespace

std::vector<IlForm> check_pass_pipeline(std::span<const Pass> passes, const observe::PassLog &log, IlForm input_form) {
  if (static_cast<std::size_t>(input_form) >= form_names.size()) throw std::invalid_argument("unknown input IL form");
  else if (!log.runs.empty() && log.runs.front().pass != Pass::Input)
    throw std::invalid_argument("pass log must start with the input run");
  PipelineState state{input_form, {}};
  for (std::size_t i = 1; i < log.runs.size(); ++i) check_pass(state, log.runs[i].pass, i);
  const auto first_run = std::max<std::size_t>(1, log.runs.size());

  std::vector<IlForm> forms;
  forms.reserve(passes.size());
  for (std::size_t i = 0; i < passes.size(); ++i) {
    check_pass(state, passes[i], first_run + i);
    forms.push_back(state.form);
  }
  return forms;
}

std::bitset<analysis_count> preserved_analyses(Pass pass) { return contracts.at(std::to_underlying(pass)).preserved; }

bool may_introduce_undef(Pass pass) { return contracts.at(std::to_underlying(pass)).introduces_undef; }

} // namespace pepp::tc::ssa
