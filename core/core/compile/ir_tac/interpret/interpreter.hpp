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
#include <span>
#include <string>
#include <string_view>
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/run_error_code.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// A failure while running a function.
struct RunError {
  RunErrorCode code;
  // The function and block where the run failed. Null if it failed before entering the entry function.
  const Function *fn = nullptr;
  const Block *block = nullptr;
  // The module containing fn. Null if fn is null.
  const Module *module = nullptr;
  // The symbol for NoEntry, EntryHasParameters, UndefinedSymbol, CallMismatch and UnextendedValue, or the missing
  // feature for Unsupported.
  std::string argument;
};

// Returns the error's message, after its function and block if it has them (e.g., "@f ^loop: division by zero").
std::string to_string(const RunError &error);

struct RunLimits {
  // The most instructions and terminators a run may execute, excluding nops.
  u64 steps = 10'000'000;
  // The most nested calls.
  u32 call_depth = 1000;
};

struct RunResult {
  // The entry function's result, sign-extended from its class, or nullopt if the function returns no value.
  std::optional<i64> value;
  // The number of executed instructions and terminators, counted as for RunLimits::steps.
  u64 steps = 0;
};

// Links the modules by the names of their external symbols, and runs a function of the first module. Fails if the
// function takes parameters other than main's argc and argv. Each module must pass verify() and have the first module's
// layout.
std::expected<RunResult, RunError> run(std::span<const Module *const> modules, std::string_view entry,
                                       const RunLimits &limits = {});
std::expected<RunResult, RunError> run(const Module &module, std::string_view entry, const RunLimits &limits = {});

} // namespace pepp::tc::tac
