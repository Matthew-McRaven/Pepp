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
#include "core/compile/ir_ssa/il_counters.hpp"
#include <algorithm>
#include <array>
#include "core/compile/ir_ssa/runtime_libcalls.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by IlCounter, up to FirstOp.
constexpr auto fixed_names =
    std::to_array<std::string_view>({"instructions", "blocks", "block_params", "tmps", "slot_bytes", "runtime_calls",
                                     "missing_locations", "undef_uses"});
static_assert(fixed_names.size() == std::to_underlying(IlCounter::FirstOpcode), "il_counters: name every IlCounter");

// Returns true if the call's callee is a compiler-rt function.
bool calls_runtime(const Function &fn, const Module &module, const Ins &call) {
  const SymbolAddress *address = symbol_address(fn, call.args[0]);
  return address && find_libcall_operation(module.names.text(address->symbol));
}

} // namespace

std::string_view il_counter_name(u32 index) noexcept {
  if (index < fixed_names.size()) return fixed_names[index];
  else if (index < std::to_underlying(IlCounter::FirstTerminator))
    return opcode_info(static_cast<Opcode>(index - std::to_underlying(IlCounter::FirstOpcode))).name;
  else if (index < std::to_underlying(IlCounter::Count)) {
    const u32 terminator =
        index - std::to_underlying(IlCounter::FirstTerminator) + std::to_underlying(TerminatorOp::Ret);
    return terminator_info(static_cast<TerminatorOp>(terminator)).name;
  }
  return {};
}

std::string_view pass_counter_name(std::span<const std::string_view> names, u32 index) noexcept {
  if (index < first_pass_counter || index - first_pass_counter >= names.size()) return {};
  return names[index - first_pass_counter];
}

u64 count_undef_uses(const Function &fn) {
  u64 ret = 0;
  for (const Block *block : fn.blocks) for_each_use(fn, *block, [&](Ref arg) { ret += arg == undef; });
  return ret;
}

std::vector<u64> count_il(const Function &fn, const Module &module) {
  std::vector<u64> counters(std::to_underlying(IlCounter::Count), 0);
  const auto counter = [&](IlCounter id) -> u64 & { return counters[std::to_underlying(id)]; };
  counter(IlCounter::Blocks) = fn.blocks.size();
  bts::DynamicBitset defined(fn.tmps.size());
  for (const Block *block : fn.blocks) {
    counter(IlCounter::BlockParams) += block->params.size();
    for (const TmpID param : block->params) defined.set(param.value);
    for (const Ins &ins : block->ins) {
      if (ins.to) defined.set(ins.to.index);
      ++counters[opcode_counter(ins.op.opcode)];
      if (ins.op.opcode == Opcode::Nop) continue;
      ++counter(IlCounter::Instructions);
      if (!ins.location()) ++counter(IlCounter::MissingLocations);
      if (ins.op.opcode == Opcode::Alloc) {
        const i64 size = integer_constant(fn, ins.args[0]).value_or(0);
        counter(IlCounter::SlotBytes) += static_cast<u64>(std::max<i64>(size, 0));
      } else if (ins.op.opcode == Opcode::Call && calls_runtime(fn, module, ins)) {
        ++counter(IlCounter::RuntimeCalls);
      }
    }
    if (block->terminator.op != TerminatorOp::None) ++counters[terminator_counter(block->terminator.op)];
  }
  counter(IlCounter::Tmps) = defined.count();
  counter(IlCounter::UndefUses) = count_undef_uses(fn);
  return counters;
}

void record_run(observe::PassLog &log, Pass pass, const Module &module) {
  observe::PassRun run;
  run.pass = pass;
  run.functions.reserve(module.functions.size());
  for (const auto &fn : module.functions) run.functions.emplace_back().name = module.names.text(fn->name);
  log.runs.push_back(std::move(run));
}

void count_run(observe::PassRun &run, const Module &module) {
  run.counters.resize(std::to_underlying(IlCounter::Count));
  for (std::size_t i = 0; i < module.functions.size(); ++i) {
    auto &counters = run.functions[i].counters;
    counters = count_il(*module.functions[i], module);
    for (u32 j = 0; j < run.counters.size(); ++j) run.counters[j] += counters[j];
  }
}

} // namespace pepp::tc::ssa
