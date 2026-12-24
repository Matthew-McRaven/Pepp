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
#include <vector>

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
  // Empty for an unimplemented pass.
  std::span<const FormTransition> forms;
  std::bitset<analysis_count> preserved;
  // If false, run_passes() rejects the pass for adding undef to a function that had none.
  bool introduces_undef = false;
};

const auto general_or_ssa = mask({IlForm::General, IlForm::SSA});
const std::array preserving{FormTransition{general_or_ssa, std::nullopt}};
const std::array preserving_with_tac{FormTransition{mask({IlForm::General, IlForm::SSA, IlForm::TAC}), std::nullopt}};
const std::array builds_ssa{FormTransition{general_or_ssa, IlForm::SSA}};
const std::array builds_tac{FormTransition{mask({IlForm::SSA}), IlForm::TAC}};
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
  rows[std::to_underlying(Pass::BuildSSA)] = {builds_ssa};
  rows[std::to_underlying(Pass::BuildTAC)] = {builds_tac};
  rows[std::to_underlying(Pass::CoalesceStackSlots)] = {requires_ssa, cfg_analyses};
  rows[std::to_underlying(Pass::EliminateRedundantLoads)] = {requires_ssa, cfg_analyses};
  rows[std::to_underlying(Pass::ExpandLibcalls)] = {preserving, cfg_analyses};
  rows[std::to_underlying(Pass::GlobalCodeMotion)] = {repairs_dominance};
  rows[std::to_underlying(Pass::GlobalValueNumbering)] = {breaks_dominance};
  rows[std::to_underlying(Pass::Inline)] = {.forms = preserving, .preserved = {}, .introduces_undef = true};
  rows[std::to_underlying(Pass::LowerSwitches)] = {requires_tac};
  rows[std::to_underlying(Pass::PlaceBlocks)] = {requires_tac};
  rows[std::to_underlying(Pass::Promote)] = {
      .forms = general_output, .preserved = cfg_analyses, .introduces_undef = true};
  rows[std::to_underlying(Pass::RemoveUnreachableBlocks)] = {preserving_with_tac};
  rows[std::to_underlying(Pass::ScalarReplacementOfAggregates)] = {
      .forms = preserving, .preserved = cfg_analyses, .introduces_undef = true};
  rows[std::to_underlying(Pass::SimplifyCFG)] = {preserves_ssa_form};
  rows[std::to_underlying(Pass::SimplifyJumps)] = {requires_tac};
  rows[std::to_underlying(Pass::StrengthReduction)] = {preserving, cfg_analyses};
  rows[std::to_underlying(Pass::TailRecursionElimination)] = {requires_ssa};
  return rows;
}();

[[noreturn]] void reject_form(Pass pass, std::size_t run_index, IlForm form,
                              std::span<const FormTransition> transitions) {
  std::bitset<form_count> accepted;
  for (const auto &transition : transitions) accepted |= transition.inputs;
  std::vector<std::string_view> names;
  for (std::size_t i = 0; i < accepted.size(); ++i)
    if (accepted.test(i)) names.push_back(il_form_name(static_cast<IlForm>(i)));
  throw std::invalid_argument(fmt::format("run {} ({}): expected {}, got {}", run_index, pass_name(pass),
                                          fmt::join(names, " or "), il_form_name(form)));
}

// Returns the output form of the pass.
IlForm check_pass(IlForm form, Pass pass, std::size_t run_index) {
  const auto index = static_cast<std::size_t>(pass);
  if (index >= contracts.size() || pass == Pass::Input || pass == Pass::Impossible)
    throw std::invalid_argument(fmt::format("run {} ({}): cannot schedule this pass", run_index, pass_name(pass)));

  const auto &contract = contracts[index];
  if (contract.forms.empty())
    throw std::invalid_argument(fmt::format("run {} ({}): pass is unimplemented", run_index, pass_name(pass)));
  const auto transition = std::ranges::find_if(contract.forms, [&](const FormTransition &row) {
    return row.inputs.test(std::to_underlying(form));
  });
  if (transition == contract.forms.end()) reject_form(pass, run_index, form, contract.forms);
  return transition->output.value_or(form);
}

} // namespace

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

std::bitset<analysis_count> preserved_analyses(Pass pass) { return contracts.at(std::to_underlying(pass)).preserved; }

bool may_introduce_undef(Pass pass) { return contracts.at(std::to_underlying(pass)).introduces_undef; }

} // namespace pepp::tc::ssa
