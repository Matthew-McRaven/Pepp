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

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/pass.hpp"
#include "core/integers.h"

namespace pepp::tc::remarks {
struct PassLog;
struct RemarkInfo;
} // namespace pepp::tc::remarks

namespace pepp::tc::tac {
class PassContext;
struct Module;

enum class PrintIRMode { None, SelectedPasses, EveryPass, ChangedFunctions };

struct PrintIROptions {
  std::span<const Pass> after;
  std::span<const std::string> functions;
  PrintIRMode mode = PrintIRMode::None;

  bool should_print_after_pass(Pass pass) const;
  bool is_function_in_print_list(std::string_view function) const;
};

// Receives the pipeline through the pass whose transform or verification threw.
using PassFailureHandler = std::function<void(std::span<const Pass>)>;

struct PassRunOptions {
  const PrintIROptions *print_ir = nullptr;
  // Must return normally.
  PassFailureHandler on_failure;
  // If false, skip the IL counts, and set FunctionRecord::changed only under PrintIRMode::ChangedFunctions.
  bool records_tac = true;
  // If true, verify the IL after each pass, and reject undef operands added by a pass that is not exempt. If false,
  // verify it only after the last pass.
  bool verify_each = false;
};

// pass_manager.cpp lists each pass's IL forms. verify() must accept each pass's input and output.

// Returns the output form of each scheduled pass. Throws std::invalid_argument for an invalid sequence.
std::vector<TACForm> check_pass_pipeline(std::span<const Pass> passes, TACForm input_form = TACForm::SSA);

// Returns the name of a shared counter or of one of the pass's own, or an empty view for an unknown index.
std::string_view counter_name(Pass pass, u32 index) noexcept;
// Throws std::logic_error if the pass has no such remark.
const remarks::RemarkInfo &remark_info(Pass pass, u32 name);

// Rejects an invalid pipeline before running. An empty log starts with a run for the input. Callers must pass valid IL,
// and the last run of a populated log must describe the module. A failing pass may leave the module partly rewritten.
void run_passes(Module &module, std::span<const Pass> passes, remarks::PassLog &log, PassContext &context,
                const PassRunOptions &options = {});

} // namespace pepp::tc::tac
