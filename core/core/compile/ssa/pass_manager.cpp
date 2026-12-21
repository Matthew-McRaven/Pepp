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
#include "core/compile/ssa/pass_manager.hpp"
#include <fmt/format.h>
#include <stdexcept>
#include "core/compile/ssa/analysis/il_counters.hpp"
#include "core/compile/ssa/transforms/build_ssa.hpp"
#include "core/compile/ssa/transforms/libcalls.hpp"
#include "core/compile/ssa/transforms/promote.hpp"
#include "core/compile/ssa/transforms/unreachable_code.hpp"
#include "core/compile/ssa/transforms/wide_integers.hpp"
#include "core/compile/ssa/verifier.hpp"

namespace pepp::tc::ssa {
namespace {

template <typename Exception = std::logic_error>
void require_no_errors(Pass pass, const Module &module, const Function &fn, std::span<const VerifierError> errors) {
  if (errors.empty()) return;
  const auto &error = errors.front();
  throw Exception(fmt::format("{} produced invalid IL in @{}: {}", pass_name(pass), module.names.text(fn.name),
                              to_string(error.code, error.argument)));
}

void run_pass(Module &module, Pass pass) {
  switch (pass) {
  case Pass::BuildSSA:
    for (const auto &fn : module.functions) build_ssa(*fn);
    break;
  case Pass::ExpandLibcalls: expand_libcalls(module); break;
  case Pass::ExpandWideIntegers: expand_wide_integers(module); break;
  case Pass::Promote:
    for (const auto &fn : module.functions)
      require_no_errors<std::runtime_error>(pass, module, *fn, promote(*fn, module));
    break;
  case Pass::RemoveUnreachableBlocks:
    for (const auto &fn : module.functions) remove_unreachable_blocks(*fn);
    break;
  default: throw std::invalid_argument(fmt::format("{} is not an available SSA pass", pass_name(pass)));
  }

  for (const auto &fn : module.functions) {
    require_no_errors(pass, module, *fn, verify(*fn, module));
    if (pass == Pass::BuildSSA) require_no_errors(pass, module, *fn, verify_ssa(*fn, module));
  }
}

} // namespace

void run_passes(Module &module, std::span<const Pass> passes, observe::PassLog &log) {
  if (log.runs.empty()) record_run(log, Pass::Input, module);
  for (Pass pass : passes) {
    run_pass(module, pass);
    record_run(log, pass, module);
  }
}

} // namespace pepp::tc::ssa
