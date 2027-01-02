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

#include <array>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/terminator.hpp"
#include "core/compile/pass.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// Counters recorded for every IL pass. A pass's own counters start at `Count`.
enum class TACCounter : u32 {
  // Excludes nops and block terminators.
  Instructions,
  Blocks,
  // Includes the entry block's parameters, which are the function's.
  BlockParams,
  // Temporaries with at least one definition.
  Tmps,
  // Bytes reserved by allocs with a positive constant size.
  SlotBytes,
  // Calls to the compiler-rt functions added by expand_libcalls().
  RuntimeCalls,
  // Instructions without a source location, excluding nops.
  MissingLocations,
  // Operands that are undef itself, not values computed from it.
  UndefUses,
  // One counter per Opcode follows, in the order of Opcode.
  FirstOpcode,
  // One counter per TerminatorOp other than None follows, in the order of TerminatorOp.
  FirstTerminator = FirstOpcode + std::to_underlying(Opcode::Nop) + 1,
  Count = FirstTerminator + std::to_underlying(TerminatorOp::Trap) - std::to_underlying(TerminatorOp::Ret) + 1,
};

// Passes reuse the indices from this one upward.
inline constexpr u32 first_pass_counter = std::to_underlying(TACCounter::Count);

// The first name belongs to counter first_pass_counter. Returns an empty view for an index without a name.
std::string_view pass_counter_name(std::span<const std::string_view> names, u32 index) noexcept;

// Callers must pass the names in enumerator order.
template <typename Counter, typename... Names> consteval auto pass_counter_names(Names... names) {
  static_assert(sizeof...(names) == std::to_underlying(Counter::Count) - first_pass_counter,
                "pass_counter_names: pass one name per counter");
  return std::array<std::string_view, sizeof...(names)>{names...};
}

// Returns the index of the counter for an opcode.
constexpr u32 opcode_counter(Opcode opcode) noexcept {
  return std::to_underlying(TACCounter::FirstOpcode) + std::to_underlying(opcode);
}
// Returns the index of the counter for a terminator. Callers must not pass TerminatorOp::None.
constexpr u32 terminator_counter(TerminatorOp op) noexcept {
  return std::to_underlying(TACCounter::FirstTerminator) + std::to_underlying(op) -
         std::to_underlying(TerminatorOp::Ret);
}
// Returns the name of a shared counter, or an empty view for a pass's own counter.
std::string_view tac_counter_name(u32 index) noexcept;

// Returns the number of operands that are undef.
u64 count_undef_uses(const Function &fn);
// Compute all shared counters for a function.
std::vector<u64> count_tac(const Function &fn, const Module &module);
// Appends an entry without counters, which count_run() adds. Call PassContext::finish_pass() last.
void record_run(remarks::PassLog &log, Pass pass, const Module &module);
// Fill in the shared counters of a run and its functions. Call before PassContext::finish_pass().
void count_run(remarks::PassRun &run, const Module &module);

} // namespace pepp::tc::tac
