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
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "case_files.hpp"
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/pass_manager.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/pass.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "core/integers.h"
#include "parse_function.hpp"

// Sets the Module's form, runs one pass, and returns the log.
inline pepp::tc::remarks::PassLog run_module_pass(pepp::tc::tac::Module &module,
                                                  const pepp::tc::support::SourceFileTable &sources,
                                                  pepp::tc::Pass pass, pepp::tc::tac::TACForm form) {
  module.form = form;
  pepp::tc::remarks::PassLog log;
  pepp::tc::tac::PassContext context(sources, {pass});
  const pepp::tc::tac::PrintIROptions print_ir{.mode = pepp::tc::tac::PrintIRMode::EveryPass};
  pepp::tc::tac::run_passes(module, std::array{pass}, log, context, {.print_ir = &print_ir, .verify_each = true});
  return log;
}

// Like run_module_pass(), but parses text holding one function and returns its log record with the printed result.
inline pepp::tc::remarks::FunctionRecord run_pass(std::string_view text, pepp::tc::Pass pass,
                                                  pepp::tc::tac::TACForm form = pepp::tc::tac::TACForm::SSA) {
  pepp::tc::tac::Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_function(text, module, sources);
  auto log = run_module_pass(module, sources, pass, form);
  return std::move(log.runs.back().functions[0]);
}

// Returns the enumerators of the record's remarks, in order.
template <typename Name> std::vector<Name> remark_names(const pepp::tc::remarks::FunctionRecord &record) {
  std::vector<Name> ret;
  for (const auto &remark : record.remarks) ret.push_back(static_cast<Name>(remark.name));
  return ret;
}

// Returns one of the record's counters, failing the test if no pass set this counter or a later one.
template <typename Counter> u64 counter_value(const pepp::tc::remarks::FunctionRecord &record, Counter counter) {
  const auto index = std::to_underlying(counter);
  REQUIRE(index < record.counters.size());
  return record.counters[index];
}

// Returns the printed definition of a temporary, up to its trailing type (e.g., copy %v).
inline std::string definition(std::string_view text, std::string_view name) {
  const std::string prefix = "\n  " + std::string(name) + " = ";
  CAPTURE(name);
  const auto start = text.find(prefix);
  REQUIRE(start != std::string_view::npos);
  const auto rest = text.substr(start + prefix.size());
  return std::string(rest.substr(0, rest.find(" : ")));
}

// Runs the pass in the first line of an input (`; RUN: tac --passes=<pass>`), and returns the log.
inline pepp::tc::remarks::PassLog run_case(const std::string &input, pepp::tc::tac::Module &module,
                                           pepp::tc::support::SourceFileTable &sources) {
  constexpr std::string_view command = "; RUN: tac --passes=";
  const std::string text = case_files::read(input);
  REQUIRE(text.starts_with(command));
  const auto pass = pepp::tc::find_pass(text.substr(command.size(), text.find('\n') - command.size()));
  REQUIRE(pass);
  parse_module(text, module, sources);
  return run_module_pass(module, sources, *pass, module.form);
}

// Runs transforms/cases/<name>.pept like run_case(), but returns the record of one function.
inline pepp::tc::remarks::FunctionRecord run_case_function(std::string_view name, std::string_view function) {
  pepp::tc::tac::Module module;
  pepp::tc::support::SourceFileTable sources;
  auto log = run_case("compile/ir_tac/transforms/cases/" + std::string(name) + ".pept", module, sources);
  auto &functions = log.runs.back().functions;
  const auto found = std::ranges::find(functions, function, &pepp::tc::remarks::FunctionRecord::name);
  REQUIRE(found != functions.end());
  return std::move(*found);
}
