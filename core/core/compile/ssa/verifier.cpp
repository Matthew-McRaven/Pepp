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

#include "core/compile/ssa/verifier.hpp"
#include <algorithm>
#include "fmt/format.h"

namespace pepp::tc::ssa {

namespace {
// Returns the temporary's name, or an empty view for an unnamed one.
std::string_view tmp_name(const Function &fn, const Module &module, TmpID tmp) {
  return module.names.text(fn.tmps[tmp.value].name);
}

// Returns true for a constant, which takes the class of its use, or a temporary of that class. Returns false for the
// null Ref. Unlike QBE's usecheck(), rejects an i64 temporary used as i32.
bool accepts_use(const Function &fn, Ref ref, std::optional<ValueClass> cls) {
  return ref.kind != RefKind::Tmp || (ref && fn.tmps[ref.index].cls == cls);
}

// Returns true if a brif can test the operand. Undef and symbol addresses count as integers.
bool is_integer_value(const Function &fn, Ref ref) {
  if (ref.kind == RefKind::Tmp) return is_integer(fn.tmps[ref.index].cls);
  return ref.kind == RefKind::Con && !float_bits(fn.cons[ref.index]);
}

// Reports each rule broken by an instruction's result, class and operands, adding the name quoted by the message.
template <typename Report> void verify_ins(const Function &fn, const Module &module, const Ins &ins, Report &&report) {
  const OpInfo &info = op_info(ins.op.op);
  if (ins.op.op != Op::Call && info.flags.zero_results == static_cast<bool>(ins.to))
    report(VerifierErrorCode::Result_Count, info.name);
  else if (ins.to && fn.tmps[ins.to.index].cls != ins.cls)
    report(VerifierErrorCode::Class_Mismatch, tmp_name(fn, module, ins.to.tmp_id()));

  // operand_class() relies on accepts_class() to check the instruction's class.
  if (!accepts_type(ins.op) || !accepts_class(ins.op, ins.cls, module.layout) ||
      (info.format == OperationFormat::Compare && !compare_flags(ins.op.predicate(), ins.op.type())))
    return report(VerifierErrorCode::Operation_Invalid, info.name);
  const auto constraints = info.operand_constraints();
  // The second operand of a Call is its call site, which verify_call() checks.
  const std::size_t checked_count = ins.op.op == Op::Call ? 1 : ins.args.size();
  for (std::size_t i = 0; i < checked_count; ++i) {
    const Ref arg = ins.args[i];
    if (static_cast<bool>(arg) != (constraints[i] != OperandConstraint::None))
      return report(VerifierErrorCode::Operand_Count, info.name);
    else if (arg) {
      const auto cls = operand_class(constraints[i], ins.cls, module.layout, ins.op.unchecked_type());
      if (!cls) return report(VerifierErrorCode::Operation_Invalid, info.name);
      else if (!accepts_use(fn, arg, cls))
        report(VerifierErrorCode::Operand_Mismatch, tmp_name(fn, module, arg.tmp_id()));
    }
  }
}

// Reports each rule broken by a Call, adding the temporary's name for an argument of the wrong class.
template <typename Report> void verify_call(const Function &fn, const Module &module, const Ins &ins, Report &&report) {
  const Ref target = ins.args[1];
  if (target.kind != RefKind::Call || !target.call_id() || target.index >= fn.calls.size())
    return report(VerifierErrorCode::CallSite_Invalid);
  const CallSite &site = fn.calls[target.index];
  const auto params = site.signature.params;
  if (site.args.size() != params.size()) report(VerifierErrorCode::CallArgument_Count);
  else
    for (std::size_t i = 0; i < params.size(); ++i) {
      const Ref arg = site.args[i];
      if (!accepts_use(fn, arg, promoted_class(params[i].type)))
        report(VerifierErrorCode::CallArgument_Mismatch, tmp_name(fn, module, arg.tmp_id()));
    }
  // For a signature without a result, promoted_class() returns nullopt, which differs from every class.
  if (ins.to && ins.cls != promoted_class(site.signature.result.type)) report(VerifierErrorCode::CallResult_Mismatch);
}
} // namespace

std::vector<VerifierError> verify(const Function &fn, const Module &module) {
  if (fn.blocks.empty()) return {{VerifierErrorCode::Block_Expected}};
  std::vector<VerifierError> ret;
  for (const Block *block : fn.blocks) {
    const auto report = [&](VerifierErrorCode code, std::optional<u32> ins, std::string_view argument = {}) {
      ret.push_back({code, block, ins, std::string(argument)});
    };
    for (auto it = block->params.begin(); it != block->params.end(); ++it)
      if (std::ranges::contains(block->params.begin(), it, *it))
        report(VerifierErrorCode::Parameter_Repeated, std::nullopt, tmp_name(fn, module, *it));
    if (block == fn.start()) {
      const auto params = fn.signature.params;
      if (block->params.size() != params.size())
        report(VerifierErrorCode::Parameter_Count, std::nullopt, module.names.text(block->name));
      else
        for (std::size_t i = 0; i < params.size(); ++i)
          if (fn.tmps[block->params[i].value].cls != promoted_class(params[i].type))
            report(VerifierErrorCode::Parameter_Mismatch, std::nullopt, tmp_name(fn, module, block->params[i]));
    }

    for (u32 i = 0; i < block->ins.size(); ++i) {
      const auto report_ins = [&](VerifierErrorCode code, std::string_view argument = {}) {
        report(code, i, argument);
      };
      verify_ins(fn, module, block->ins[i], report_ins);
      if (block->ins[i].op.op == Op::Call) verify_call(fn, module, block->ins[i], report_ins);
    }

    const Jump &jump = block->jump;
    const auto jump_ins = static_cast<u32>(block->ins.size());
    if (jump.op == JumpOp::None) report(VerifierErrorCode::Jump_Expected, jump_ins, module.names.text(block->name));
    if (jump.op == JumpOp::Ret && static_cast<bool>(jump.arg) != (fn.signature.result.type.bits != 0))
      report(VerifierErrorCode::Return_Mismatch, jump_ins);
    else if (jump.op == JumpOp::Ret && jump.arg && !accepts_use(fn, jump.arg, promoted_class(fn.signature.result.type)))
      report(VerifierErrorCode::ReturnValue_Mismatch, jump_ins, tmp_name(fn, module, jump.arg.tmp_id()));
    else if (jump.op == JumpOp::Brif && !(jump.arg && is_integer_value(fn, jump.arg)))
      report(VerifierErrorCode::Condition_Mismatch, jump_ins);
    for (const BlockCall &target : jump.successors()) {
      const Block *to = target.block;
      // Only a block placed in this function sits at its id in fn.blocks.
      if (!to || to->id >= fn.blocks.size() || fn.blocks[to->id] != to)
        report(VerifierErrorCode::Block_Invalid, jump_ins);
      else if (to == fn.start()) report(VerifierErrorCode::Start_Targeted, jump_ins, module.names.text(to->name));
      else if (target.args.size() != to->params.size())
        report(VerifierErrorCode::Argument_Count, jump_ins, module.names.text(to->name));
      else
        for (std::size_t i = 0; i < to->params.size(); ++i)
          if (!accepts_use(fn, target.args[i], fn.tmps[to->params[i].value].cls))
            report(VerifierErrorCode::Argument_Mismatch, jump_ins, tmp_name(fn, module, target.args[i].tmp_id()));
    }
  }
  return ret;
}

std::vector<VerifierError> verify(const DataDefinition &data, const Module &module) {
  std::vector<VerifierError> ret;
  const DataType pointer = pointer_type(module.layout);
  for (u32 i = 0; i < data.items.size(); ++i) {
    const auto *item = std::get_if<DataValue>(&data.items[i]);
    const auto *address = item ? std::get_if<SymbolAddress>(&item->value.value) : nullptr;
    if (address && item->type != pointer)
      ret.push_back(
          {VerifierErrorCode::DataType_Mismatch, nullptr, i, std::string(module.names.text(address->symbol))});
  }
  return ret;
}

std::string to_string(VerifierErrorCode code, std::string_view argument) {
  switch (code) {
  case VerifierErrorCode::Block_Invalid: return "A jump target is not a block of the function";
  case VerifierErrorCode::Start_Targeted: return fmt::format("A jump cannot target the start block ^{}", argument);
  case VerifierErrorCode::Argument_Count: return fmt::format("Wrong number of arguments for ^{}", argument);
  case VerifierErrorCode::Return_Mismatch: return "A ret must have a value if and only if the function has a result";
  case VerifierErrorCode::Block_Expected: return "A function must have a block";
  case VerifierErrorCode::Jump_Expected: return fmt::format("Block ^{} has no jump", argument);
  case VerifierErrorCode::Parameter_Count: return fmt::format("Wrong number of parameters for ^{}", argument);
  case VerifierErrorCode::Parameter_Mismatch:
    return fmt::format("The class of parameter %{} does not match the signature", argument);
  case VerifierErrorCode::Parameter_Repeated: return fmt::format("Repeated parameter %{}", argument);
  case VerifierErrorCode::CallSite_Invalid: return "A call's second operand is not a call site of the function";
  case VerifierErrorCode::CallArgument_Count: return "A call needs one argument for each parameter of its signature";
  case VerifierErrorCode::CallArgument_Mismatch:
    return fmt::format("The class of argument %{} does not match the signature", argument);
  case VerifierErrorCode::CallResult_Mismatch: return "The class of a call's result does not match the signature";
  case VerifierErrorCode::DataType_Mismatch:
    return fmt::format("The address of @{} needs the i type as wide as a pointer", argument);
  case VerifierErrorCode::Operation_Invalid: return fmt::format("Wrong class or data type for {}", argument);
  case VerifierErrorCode::Operand_Count: return fmt::format("Wrong number of operands for {}", argument);
  case VerifierErrorCode::Result_Count: return fmt::format("Wrong number of results for {}", argument);
  case VerifierErrorCode::Class_Mismatch: return fmt::format("Value %{} is given two classes", argument);
  case VerifierErrorCode::Operand_Mismatch:
    return fmt::format("The class of operand %{} does not match the operation", argument);
  case VerifierErrorCode::Argument_Mismatch:
    return fmt::format("The class of argument %{} does not match the parameter", argument);
  case VerifierErrorCode::ReturnValue_Mismatch:
    return fmt::format("The class of ret value %{} does not match the signature", argument);
  case VerifierErrorCode::Condition_Mismatch: return "The condition of a brif must be an integer";
  }
  return {};
}

} // namespace pepp::tc::ssa
