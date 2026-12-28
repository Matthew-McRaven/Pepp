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

#include "core/compile/ir_ssa/transforms/inline_functions.hpp"
#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/call_graph.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/remove_unreachable_blocks.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "fmt/format.h"

namespace pepp::tc::ssa {
namespace {

// The largest inline_cost() of an inlined callee which is external, address-taken or called more than once.
constexpr u32 inline_threshold = 15;

enum class MissedReason : u8 {
  Recursive,
  CommonLinkage,
  Variadic,
  SignatureMismatch,
  AggregateTooLarge,
  DynamicAlloc,
  TooCostly,
};

// Indexed by MissedReason. Each reason completes "@<callee> not inlined because ...", and replacement fields receive
// the cost, then the threshold.
constexpr std::array missed_remarks{
    MissedRemark{"Recursive", "it is recursive"},
    MissedRemark{"CommonLinkage", "the linker may pick another common definition"},
    MissedRemark{"Variadic", "it takes variable arguments"},
    MissedRemark{"SignatureMismatch", "the call's signature differs from the definition's"},
    MissedRemark{"AggregateTooLarge", "an aggregate is too large for one blit"},
    MissedRemark{"DynamicAlloc", "it has a non-static alloc"},
    MissedRemark{"TooCostly", "its cost {} exceeds the threshold {}"},
};
static_assert(missed_remarks.size() == std::to_underlying(MissedReason::TooCostly) + 1,
              "inline: give every MissedReason a remark");

struct InlineFunctionInfo {
  const CallGraph &graph;
  const Module &module;
  // The inline_cost() of each function visited before the caller.
  const std::unordered_map<const Function *, u32> &costs;
  PassContext &context;
  Function &caller;
  // inline_calls() inserts these at the top of the caller's entry block after inlining every call.
  std::vector<Ins> allocs = {};
};

bool aggregates_fit_blit(const Module &module, const Signature &signature) {
  const auto fits_blit = [&](const AbiParam &param) {
    return !param.aggregate || module.types[param.aggregate.value].layout.size <= Operation::max_size;
  };
  return fits_blit(signature.result) && std::ranges::all_of(signature.params, fits_blit);
}

// Returns the number of instructions likely to survive the later passes. Does not count loads and stores of slots,
// since promote removes most slots.
u32 inline_cost(const Function &fn) {
  const UseDefLists lists(fn);
  const auto is_slot = [&](Ref address) {
    if (!address.is_tmp() || lists.def_count(address.tmp_id()) != 1) return false;
    const Ins *definition = lists.def_ins(address.tmp_id());
    return definition && definition->op.opcode == Opcode::Alloc;
  };
  const auto counts = [&](const Ins &ins) {
    const Opcode opcode = ins.op.opcode;
    if (opcode == Opcode::Nop || opcode == Opcode::Alloc || opcode == Opcode::Copy) return false;
    else if (opcode == Opcode::Load) return !is_slot(ins.args[0]);
    else if (opcode == Opcode::Store) return !is_slot(ins.args[1]);
    return true;
  };
  u32 cost = 0;
  for (const Block *block : fn.blocks) cost += static_cast<u32>(std::ranges::count_if(block->ins, counts));
  return cost;
}

// Returns true if the function is internal and its only use is one direct call.
bool is_sole_call_to_internal(const CallGraph &graph, const Function &callee) {
  return callee.linkage == Linkage::Internal && graph.direct_call_count(callee) == 1 &&
         !graph.has_address_taken(callee);
}

// Returns nullopt if a copy of the callee's body can replace the direct call.
std::optional<MissedReason> missed_reason(const InlineFunctionInfo &info, const Ins &call, const Function &callee) {
  const Signature &call_signature = call_site(info.caller, call).signature;
  if (info.graph.is_recursive(callee)) return MissedReason::Recursive;
  else if (callee.linkage == Linkage::Common) return MissedReason::CommonLinkage;
  else if (callee.signature.variadic) return MissedReason::Variadic;
  else if (!same_signature(call_signature, callee.signature)) return MissedReason::SignatureMismatch;
  else if (!aggregates_fit_blit(info.module, callee.signature)) return MissedReason::AggregateTooLarge;
  else if (!has_only_static_allocs(callee)) return MissedReason::DynamicAlloc;
  else if (!is_sole_call_to_internal(info.graph, callee) && info.costs.at(&callee) > inline_threshold)
    return MissedReason::TooCostly;
  return std::nullopt;
}

void remark_missed(const InlineFunctionInfo &info, const Ins &call, const Function &callee, MissedReason reason) {
  const auto &remark = missed_remarks[std::to_underlying(reason)];
  // A recursive callee may lack a cost.
  const u32 cost = reason == MissedReason::TooCostly ? info.costs.at(&callee) : 0;
  info.context.remark(info.caller, observe::RemarkType::Missed, std::string(remark.name),
                      fmt::format("@{} not inlined because {}", info.module.names.text(callee.name),
                                  fmt::format(fmt::runtime(remark.reason), cost, inline_threshold)),
                      call.location());
}

void remark_inlined(const InlineFunctionInfo &info, const Ins &call, const Function &callee) {
  const std::string_view name = info.module.names.text(callee.name);
  const u32 cost = info.costs.at(&callee);
  std::string message = is_sole_call_to_internal(info.graph, callee)
                            ? fmt::format("@{} inlined with cost {} as its only use", name, cost)
                            : fmt::format("@{} inlined with cost {} and threshold {}", name, cost, inline_threshold);
  info.context.remark(info.caller, observe::RemarkType::Applied, "Inlined", std::move(message), call.location());
}

// Returns the block's size if it has no call to inline. Reports a missed remark for each call kept on the way.
std::size_t find_call_to_inline(const InlineFunctionInfo &info, const Block &block) {
  for (std::size_t i = 0; i < block.ins.size(); ++i) {
    const Function *callee = info.graph.direct_callee(info.caller, block.ins[i]);
    if (!callee) continue;
    const auto reason = missed_reason(info, block.ins[i], *callee);
    if (!reason) return i;
    else if (info.context.keeps_remarks()) remark_missed(info, block.ins[i], *callee, *reason);
  }
  return block.ins.size();
}

// Maps the values of one inlined copy of a callee.
class ValueMapper {
public:
  ValueMapper(Function &caller, const Function &callee) : _caller(caller), _callee(callee), _tmps(callee.tmps.size()) {
    for (u32 i = 1; i < callee.tmps.size(); ++i) _tmps[i] = caller.new_tmp(callee.tmps[i].cls, callee.tmps[i].name);
  }

  // Copies a constant or call site into the caller.
  Ref map_value(Ref ref) {
    if (ref.kind == RefKind::Tmp) return _tmps[ref.index];
    else if (ref.kind == RefKind::Con) return _caller.get_con(_callee.cons[ref.index]);
    const CallSite &site = _callee.calls[ref.index];
    std::vector<Ref> args;
    for (const Ref arg : site.args) args.push_back(map_value(arg));
    return _caller.new_call_site({args, site.signature});
  }

private:
  Function &_caller;
  const Function &_callee;
  // Indexed by the callee's TmpID. Index 0 is the null Ref.
  std::vector<Ref> _tmps;
};

// Removes a call, and returns a new block holding everything after it, terminator included.
Block *split_after_call(Function &caller, Block &block, std::size_t ins_index) {
  Block *rest = caller.new_block(block.name);
  const auto call = std::next(block.ins.begin(), ins_index);
  rest->ins.assign(std::next(call), block.ins.end());
  block.ins.erase(call, block.ins.end());
  rest->terminator = std::exchange(block.terminator, {});
  return rest;
}

// Returns the address of a new slot for an aggregate. Appends the alloc to info.allocs.
Ref add_slot(InlineFunctionInfo &info, Builder &builder, TypeID type, bts::StringID name) {
  const ObjectLayout &layout = info.module.types[type.value].layout;
  const ValueClass pointer = pointer_class(info.module.layout).value();
  info.allocs.push_back(builder.new_alloc(pointer, layout.size, layout.align, name));
  return info.allocs.back().to;
}

// Defines a scalar result as a parameter of the following block, and returns null. For an aggregate result, defines it
// as a copy of a new slot's address and returns the slot.
Ref define_result(InlineFunctionInfo &info, Builder &builder, const Ins &call, TypeID aggregate, Block &rest) {
  if (!call.to) return {};
  else if (!aggregate) {
    builder.append_block_param(&rest, call.to);
    return {};
  }
  const Ref slot = add_slot(info, builder, aggregate, info.caller.tmps[call.to.index].name);
  Ins copy{{Opcode::Copy}, call.cls, call.to, {slot}};
  copy.set_location(call.location());
  rest.ins.insert(rest.ins.begin(), copy);
  return slot;
}

void place_copy(Builder &builder, ValueMapper &values, const Function &callee, const Ins &ins) {
  builder.set_current_location(callee.locations[ins.location().value]);
  Ins copy = ins;
  copy.set_location({});
  copy.to = values.map_value(ins.to);
  for (Ref &arg : copy.args) arg = values.map_value(arg);
  builder.place(copy);
}

// Finds successors in the copies by the callee's Block::id. A ret jumps to the block after the call.
Terminator copy_terminator(ValueMapper &values, const Terminator &terminator, std::span<Block *const> copies,
                           Block *rest) {
  if (terminator.op == TerminatorOp::Ret) {
    Terminator to_rest{.op = TerminatorOp::Jump, .successors = {{.block = rest}}};
    // Only a scalar result gives the block after the call a parameter.
    if (!rest->params.empty()) to_rest.successors[0].args = {values.map_value(terminator.arg)};
    return to_rest;
  }
  Terminator copy = terminator;
  copy.arg = values.map_value(terminator.arg);
  for (BlockCall &successor : copy.successors) {
    successor.block = copies[successor.block->id];
    for (Ref &arg : successor.args) arg = values.map_value(arg);
  }
  return copy;
}

// Defines each parameter of the callee as a copy of its argument or, for byval, of the address of a new slot.
void copy_arguments(InlineFunctionInfo &info, Builder &builder, ValueMapper &values, const Function &callee,
                    std::span<const Ref> args) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const TmpID param = callee.entry()->params[i];
    const AbiParam &abi = callee.signature.params[i];
    Ref value = args[i];
    // The callee may write to its byval parameter, so pass it a copy of the argument.
    if (abi.is_byval()) {
      value = add_slot(info, builder, abi.aggregate, callee.tmps[param.value].name);
      builder.place_blit(info.module.types[abi.aggregate.value].layout.size, args[i], value);
    }
    // General IL may reassign a parameter, so give each one its own temporary.
    builder.place(Ins{{Opcode::Copy}, callee.tmps[param.value].cls, values.map_value(Ref::tmp(param)), {value}});
  }
}

// Appends the new allocs to info.allocs. Returns the index of the block holding the instructions after the call.
std::size_t inline_call(InlineFunctionInfo &info, std::size_t block_index, std::size_t ins_index,
                        const Function &callee) {
  Function &caller = info.caller;
  Builder builder(caller);
  Block &block = *caller.blocks[block_index];
  const Ins call = block.ins[ins_index];
  // New call sites may move Function::calls, but the span points into the arena.
  const std::span<const Ref> args = call_site(caller, call).args;
  Block *rest = split_after_call(caller, block, ins_index);
  const TypeID result_aggregate = callee.signature.result.aggregate;
  const Ref result_slot = define_result(info, builder, call, result_aggregate, *rest);

  ValueMapper values(caller, callee);
  // Indexed by the callee's Block::id. Index 0, the copy of the callee's entry block, is the block holding the call.
  std::vector<Block *> copies{&block};
  for (const Block *from : callee.blocks | std::views::drop(1)) {
    Block *copy = copies.emplace_back(caller.new_block(from->name));
    for (const TmpID param : from->params) builder.append_block_param(copy, values.map_value(Ref::tmp(param)));
  }
  caller.blocks.insert(caller.blocks.begin() + block_index + 1, copies.begin() + 1, copies.end());
  caller.blocks.insert(caller.blocks.begin() + block_index + copies.size(), rest);
  // switch_to_block() appends a block again unless Block::id gives its position.
  renumber_blocks(caller);

  // Copy the location, since the set_current_location() calls below may reallocate Function::locations.
  const support::SourceLocation location = caller.locations[call.location().value];
  builder.switch_to_block(&block);
  builder.set_current_location(location);
  copy_arguments(info, builder, values, callee, args);
  for (std::size_t i = 0; i < copies.size(); ++i) {
    builder.switch_to_block(copies[i]);
    for (const Ins &ins : callee.blocks[i]->ins) {
      place_copy(builder, values, callee, ins);
      if (ins.op.opcode == Opcode::Alloc) {
        info.allocs.push_back(copies[i]->ins.back());
        copies[i]->ins.pop_back();
      }
    }
    const Terminator &terminator = callee.blocks[i]->terminator;
    if (result_slot && terminator.op == TerminatorOp::Ret) {
      builder.set_current_location(location);
      const u32 size = info.module.types[result_aggregate.value].layout.size;
      builder.place_blit(size, values.map_value(terminator.arg), result_slot);
    }
    builder.place_terminator(copy_terminator(values, terminator, copies, rest));
  }
  return block_index + copies.size();
}

// Places the new allocs in the entry block, and returns the callee of each inlined call.
std::vector<const Function *> inline_calls(InlineFunctionInfo &info) {
  std::vector<const Function *> inlined;
  Function &caller = info.caller;
  std::size_t block_index = 0;
  while (block_index < caller.blocks.size()) {
    const Block &block = *caller.blocks[block_index];
    const std::size_t ins_index = find_call_to_inline(info, block);
    if (ins_index == block.ins.size()) ++block_index;
    else {
      const Ins &call = block.ins[ins_index];
      const Function &callee = *info.graph.direct_callee(caller, call);
      if (info.context.keeps_remarks()) remark_inlined(info, call, callee);
      inlined.push_back(&callee);
      // Skips the copied blocks, since the pass kept their calls while visiting the callee.
      block_index = inline_call(info, block_index, ins_index, callee);
    }
  }
  std::vector<Ins> &entry_ins = caller.entry()->ins;
  entry_ins.insert(entry_ins.begin(), info.allocs.begin(), info.allocs.end());
  // A callee that never returns leaves the code after its call unreachable.
  if (!inlined.empty()) remove_unreachable_blocks(caller);
  return inlined;
}
} // namespace

void inline_functions(Module &module, PassContext &context) {
  // A copied call was also kept in its original function, so the erase below never removes its callee.
  const CallGraph graph(module);
  std::unordered_map<const Function *, u32> costs;
  // Each count includes the calls inlined into the function's callees.
  std::unordered_map<const Function *, u64> calls_inlined;
  // The number of inlined direct calls of each callee.
  std::unordered_map<const Function *, u32> inlined_calls;
  for (u32 component = 0; component < graph.component_count(); ++component)
    for (Function *caller : graph.component(component)) {
      InlineFunctionInfo info{.graph = graph, .module = module, .costs = costs, .context = context, .caller = *caller};
      for (const Function *callee : inline_calls(info)) {
        calls_inlined[caller] += 1 + calls_inlined[callee];
        ++inlined_calls[callee];
      }
      costs.emplace(caller, inline_cost(*caller));
    }
  std::erase_if(module.functions, [&](const auto &fn) {
    const auto found = inlined_calls.find(fn.get());
    return found != inlined_calls.end() && fn->linkage == Linkage::Internal && !graph.has_address_taken(*fn) &&
           found->second == graph.direct_call_count(*fn);
  });
  for (const auto &fn : module.functions)
    context.count(*fn, InlineFunctionsCounter::CallsInlined, calls_inlined[fn.get()]);
}

} // namespace pepp::tc::ssa
