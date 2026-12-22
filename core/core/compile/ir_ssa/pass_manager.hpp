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
#include "core/compile/pass.hpp"
#include "core/integers.h"

namespace pepp::tc::observe {
struct PassLog;
}

namespace pepp::tc::ssa {
class PassContext;
struct Module;

enum class PassCaptureMode { None, SelectedPasses, EveryPass, ChangedFunctions };

struct PassSnapshotOptions {
  std::span<const Pass> after;
  std::span<const std::string> functions;
  PassCaptureMode capture = PassCaptureMode::None;

  bool captures_pass_snapshot(Pass pass) const;
  bool selects(std::string_view function) const;
};

// Receives the pipeline through the pass whose transform or verification threw.
using PassFailureHandler = std::function<void(std::span<const Pass>)>;

struct PassRunOptions {
  const PassSnapshotOptions *snapshots = nullptr;
  // Must return normally.
  PassFailureHandler on_failure;
  // Recompute the analyses preserved by each pass, and throw std::logic_error if one changed.
  bool verify_analyses = false;
};

// Returns the name of a shared counter or of one of the pass's own, or an empty view for an unknown index.
std::string_view counter_name(Pass pass, u32 index) noexcept;

// Validate the pipeline before running, then verify and record each pass. An empty log starts with the input snapshot.
// Callers must supply valid IL. A populated log must cover the pipeline from Pass::Input through the incoming module.
// A failing pass may leave the module partly rewritten.
void run_passes(Module &module, std::span<const Pass> passes, observe::PassLog &log, PassContext &context,
                const PassRunOptions &options = {});

} // namespace pepp::tc::ssa
