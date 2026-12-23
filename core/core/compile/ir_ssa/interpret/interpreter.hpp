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

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include "core/compile/ir_ssa/interpret/run_error_code.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// A failure while running a function.
struct RunError {
  RunErrorCode code;
  // The function and block where the run failed. Null if it failed before entering the entry function.
  const Function *fn = nullptr;
  const Block *block = nullptr;
  // The symbol for NoEntry, EntryHasParameters, UndefinedSymbol, CallMismatch and UnextendedValue, or the missing
  // feature for Unsupported.
  std::string argument;
};

// Returns the error's message, after its function and block if it has them (e.g., "@f ^loop: division by zero").
std::string to_string(const RunError &error, const Module &module);

struct RunLimits {
  // The most instructions and jumps a run may execute, excluding nops.
  u64 steps = 10'000'000;
  // The most nested calls. Each one recurses on the host's stack.
  u32 call_depth = 1000;
};

struct RunResult {
  // The entry function's result, sign-extended from its class, or nullopt if the function returns no value.
  std::optional<i64> value;
  // The number of executed instructions and jumps, counted as for RunLimits::steps.
  u64 steps = 0;
};

// Fails if the named function takes parameters. The module must pass verify().
std::expected<RunResult, RunError> run(const Module &module, std::string_view entry, const RunLimits &limits = {});

} // namespace pepp::tc::ssa
