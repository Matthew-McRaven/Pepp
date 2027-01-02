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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_tac/verifier.hpp"
#include <algorithm>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/dominator_tree.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/names.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "fmt/format.h"

namespace pepp::tc::tac {

namespace {
// A constant takes the class of its use. Rejects the null Ref and a temporary of another class, even i64 used as i32.
bool accepts_use(const Function &fn, Ref ref, std::optional<ValueClass> cls) {
  return ref.kind != RefKind::Tmp || (ref && fn.tmps[ref.index].cls == cls);
}

// Returns true if a brif can test the operand, i.e., it is neither a float temporary nor a float constant.
bool is_integer_value(const Function &fn, Ref ref) {
  if (ref.kind == RefKind::Tmp) return is_integer(fn.tmps[ref.index].cls);
  return ref.kind != RefKind::Con || !float_bits(fn.cons[ref.index]);
}

// Returns true for a temporary, constant, register or stack slot passing Function::is_valid().
bool is_value(const Function &fn, Ref ref) {
  return ref.kind != RefKind::Call && ref.kind != RefKind::Mem && fn.is_valid(ref);
}

// Returns true for a value, or for a memory operand whose base is a value other than a constant.
bool is_value_or_address(const Function &fn, Ref ref) {
  const Ref base = fn.is_valid(ref) ? base_of(fn, ref) : ref;
  return is_value(fn, base) && (base == ref || base.kind != RefKind::Con);
}

// Returns true if every Ref passes is_value().
bool all_values(const Function &fn, std::span<const Ref> refs) {
  return std::ranges::all_of(refs, [&](Ref ref) { return is_value(fn, ref); });
}

// Returns true for a valid Call Ref whose call site passes only values.
bool is_call_site(const Function &fn, Ref ref) {
  return ref.kind == RefKind::Call && fn.is_valid(ref) && all_values(fn, fn.calls[ref.index].args);
}

// Returns true if the result and each non-null operand are valid Refs of a kind allowed in that position.
bool has_valid_refs(const Function &fn, const Ins &ins) {
  if (ins.to && ((ins.to.kind != RefKind::Tmp && ins.to.kind != RefKind::Reg) || !fn.is_valid(ins.to))) return false;
  const auto constraints = opcode_info(ins.op.opcode).operand_constraints();
  for (std::size_t i = 0; i < ins.args.size(); ++i) {
    const Ref arg = ins.args[i];
    const bool wants_site = constraints[i] == OperandConstraint::CallSite;
    if (arg && !(wants_site ? is_call_site(fn, arg) : is_value_or_address(fn, arg))) return false;
  }
  return true;
}

// Returns true if each operand of the terminator is null or a value, and each argument to a successor is a value.
bool has_valid_refs(const Function &fn, const Terminator &terminator) {
  return (!terminator.arg || is_value(fn, terminator.arg)) && (!terminator.rhs || is_value(fn, terminator.rhs)) &&
         std::ranges::all_of(terminator.successors,
                             [&](const BlockCall &successor) { return all_values(fn, successor.args); });
}

// Rejects a non-empty field unused by the op, and the wrong number of successors.
bool has_only_used_fields(const Terminator &terminator, bool is_machine) {
  const TerminatorInfo &info = terminator_info(terminator.op);
  const bool uses_arg = terminator.op == TerminatorOp::Ret || terminator.op == TerminatorOp::Brif || info.has_cases;
  const std::size_t cases = info.has_cases ? terminator.case_values.size() : 0;
  return (uses_arg || !terminator.arg) && terminator.successors.size() == info.successor_count + cases &&
         (info.has_cases || terminator.case_values.empty()) &&
         (terminator.op == TerminatorOp::Brif || !terminator.has_comparison()) &&
         (terminator.has_comparison() || (is_machine && terminator.op == TerminatorOp::Ret) || !terminator.rhs);
}

// Returns true if the value is in the signed or unsigned range of the class.
bool fits_class(i64 value, ValueClass cls) {
  return bits::fits_signed_or_unsigned(static_cast<u64>(value), value < 0, size_of(cls) * 8);
}

// Returns true if two case values are equal after truncation to the size of the class.
bool has_repeated_case(const Terminator &terminator, ValueClass cls) {
  std::unordered_set<u64> seen;
  const u64 width = bits::mask(size_of(cls));
  return std::ranges::any_of(terminator.case_values,
                             [&](i64 value) { return !seen.insert(static_cast<u64>(value) & width).second; });
}

// Returns nullopt if the op has no cases or no rule is broken. The terminator must pass has_valid_refs() and
// has_only_used_fields().
std::optional<VerifierErrorCode> case_error(const Function &fn, const Terminator &terminator) {
  if (!terminator_info(terminator.op).has_cases) return std::nullopt;
  const std::optional<ValueClass> cls =
      terminator.arg.kind == RefKind::Tmp ? std::optional{fn.tmps[terminator.arg.index].cls} : std::nullopt;
  if (!cls || !is_integer(*cls)) return VerifierErrorCode::SwitchValue_Mismatch;
  else if (!std::ranges::all_of(terminator.case_values, [&](i64 value) { return fits_class(value, *cls); }))
    return VerifierErrorCode::CaseValue_Invalid;
  else if (has_repeated_case(terminator, *cls)) return VerifierErrorCode::CaseValue_Duplicate;
  return std::nullopt;
}

// Returns the subject of the instruction or terminator at the index, or of the block when there is no index.
VerifierErrorSubject subject_at(const Block *block, std::optional<u32> ins) {
  if (ins) return ProgramPoint{block, *ins};
  else return block;
}

// Skips the result, since a terminator's comparison has none. The instruction must pass has_valid_refs().
template <typename Report>
void verify_operands(const Function &fn, const Module &module, NameState &names, const Ins &ins, Report &&report) {
  const OpcodeInfo &info = opcode_info(ins.op.opcode);
  // operand_class() relies on accepts_class() to check the instruction's class.
  if (!accepts_type(ins.op) || !accepts_class(ins.op, ins.cls, module.subtarget.layout) ||
      (info.format == OperationFormat::Compare && !applies_to(ins.op.predicate(), ins.op.type())) ||
      (info.format == OperationFormat::Size && ins.op.size() == 0))
    return report(VerifierErrorCode::Operation_Invalid, info.name);
  const auto constraints = info.operand_constraints();
  for (std::size_t i = 0; i < ins.args.size(); ++i) {
    const Ref arg = ins.args[i];
    // verify_call() checks a call site.
    if (constraints[i] == OperandConstraint::CallSite) continue;
    else if (static_cast<bool>(arg) != (constraints[i] != OperandConstraint::None))
      return report(VerifierErrorCode::Operand_Count, info.name);
    else if (arg) {
      const auto cls = operand_class(constraints[i], ins.cls, module.subtarget.layout, ins.op.unchecked_type());
      if (!cls) return report(VerifierErrorCode::Operation_Invalid, info.name);
      else if (const Ref base = base_of(fn, arg); !accepts_use(fn, base, cls))
        report(VerifierErrorCode::Operand_Mismatch, names.tmp(base.tmp_id()));
    }
  }
}

// Stops at a wrong result count. The instruction must pass has_valid_refs().
template <typename Report>
void verify_ins(const Function &fn, const Module &module, NameState &names, const Ins &ins, Report &&report) {
  const OpcodeInfo &info = opcode_info(ins.op.opcode);
  if (static_cast<bool>(ins.to) != (ins.cls != ValueClass::None) ||
      (info.result_count == ResultCount::ZeroResults && ins.to) ||
      (info.result_count == ResultCount::OneResult && !ins.to))
    return report(VerifierErrorCode::Result_Count, info.name);
  else if (ins.to.is_tmp() && fn.tmps[ins.to.index].cls != ins.cls)
    report(VerifierErrorCode::Class_Mismatch, names.tmp(ins.to.tmp_id()));
  verify_operands(fn, module, names, ins, report);
}

// Reports only the first rule broken by the aggregate type of a parameter or result.
template <typename Report> void verify_aggregate(const AbiParam &param, const Module &module, Report &&report) {
  if (!param.aggregate && param.is_byval()) report(VerifierErrorCode::Aggregate_Expected, "");
  else if (!param.aggregate) return;
  else if (param.aggregate.value >= module.types.size())
    report(VerifierErrorCode::Aggregate_Invalid, std::to_string(param.aggregate.value));
  else if (param.type != pointer_type(module.subtarget.layout))
    report(VerifierErrorCode::Aggregate_Mismatch, to_string(param.type));
}

// Reports every invalid data type, and the first broken aggregate rule of each parameter and result.
template <typename Report> void verify_signature(const Signature &signature, const Module &module, Report &&report) {
  for (const AbiParam &param : signature.params) {
    if (!is_valid(param.type)) report(VerifierErrorCode::DataType_Invalid, to_string(param.type));
    verify_aggregate(param, module, report);
  }
  // A result of 0 bits is no result.
  const DataType result = signature.result.type;
  if (result.bits && !is_valid(result)) report(VerifierErrorCode::DataType_Invalid, to_string(result));
  verify_aggregate(signature.result, module, report);
}

// The instruction must pass has_valid_refs().
template <typename Report>
void verify_call(const Function &fn, const Module &module, NameState &names, const Ins &ins, Report &&report) {
  const Ref target = ins.args[1];
  if (!target) return report(VerifierErrorCode::CallSite_Invalid);
  const CallSite &site = fn.calls[target.index];
  verify_signature(site.signature, module, report);
  const auto params = site.signature.params;
  if (site.args.size() != params.size()) report(VerifierErrorCode::CallArgument_Count);
  else
    for (std::size_t i = 0; i < params.size(); ++i) {
      const Ref arg = site.args[i];
      if (!accepts_use(fn, arg, promoted_class(params[i].type, module.subtarget.layout)))
        report(VerifierErrorCode::CallArgument_Mismatch, names.tmp(arg.tmp_id()));
    }
  // For a signature without a result, promoted_class() returns nullopt, which differs from every class.
  if (ins.to && ins.cls != promoted_class(site.signature.result.type, module.subtarget.layout))
    report(VerifierErrorCode::CallResult_Mismatch);
}

// Returns the index of the instruction defining the temporary, or nullopt if no instruction defines it.
std::optional<u32> def_index(const UseDefLists &lists, TmpID tmp) {
  const Ins *ins = lists.def_ins(tmp);
  if (!ins) return std::nullopt;
  return static_cast<u32>(ins - lists.def_block(tmp)->ins.data());
}

// Returns the errors of verify_definitions().
std::vector<VerifierError> definition_errors(const Function &fn, NameState &names, const UseDefLists &lists) {
  std::vector<VerifierError> ret;
  for (u32 i = 1; i < fn.tmps.size(); ++i) {
    const TmpID tmp{i};
    const auto report = [&](VerifierErrorCode code, VerifierErrorSubject subject) {
      ret.push_back({.code = code, .subject = subject, .argument = std::string(names.tmp(tmp))});
    };
    if (lists.def_count(tmp) > 1)
      report(VerifierErrorCode::Definition_Duplicate, subject_at(lists.def_block(tmp), def_index(lists, tmp)));
    else if (lists.def_count(tmp) == 0)
      for (const Use &use : lists.uses(tmp)) report(VerifierErrorCode::Value_Undefined, use.point);
  }
  return ret;
}

// Returns true for an operand allowed only in the machine forms.
bool is_machine_operand(Ref ref) {
  return ref.kind == RefKind::Reg || ref.kind == RefKind::Slot || ref.kind == RefKind::Mem;
}

// Calls f on each ProgramPoint and each Ref used or defined there. Visits both a memory operand and its base.
template <typename F> void for_each_ref(const Function &fn, F &&f) {
  for (const Block *block : fn.blocks) {
    const auto terminator_index = static_cast<u32>(block->ins.size());
    for (u32 i = 0; i < terminator_index; ++i) {
      const Ins &ins = block->ins[i];
      const auto visit = [&](Ref ref) { f(ProgramPoint{block, i}, ref); };
      visit(ins.to);
      for (const Ref arg : ins.args)
        if (arg.kind == RefKind::Mem) visit(arg);
      for_each_operand(fn, ins, visit);
    }
    for_each_use(block->terminator, [&](Ref ref) { f(ProgramPoint{block, terminator_index}, ref); });
  }
}

// Returns an error for each instruction and terminator using a register, stack slot or memory operand.
std::vector<VerifierError> machine_operand_errors(const Function &fn) {
  std::vector<VerifierError> ret;
  for_each_ref(fn, [&](ProgramPoint point, Ref ref) {
    if (!is_machine_operand(ref) || (!ret.empty() && ret.back().subject == VerifierErrorSubject{point})) return;
    ret.push_back({VerifierErrorCode::MachineOperand_Unexpected, point});
  });
  return ret;
}

// Returns an error for each block parameter and each occurrence of a temporary.
std::vector<VerifierError> temporary_errors(const Function &fn, NameState &names) {
  std::vector<VerifierError> ret;
  const auto report = [&](VerifierErrorSubject subject, TmpID tmp) {
    ret.push_back(
        {.code = VerifierErrorCode::Temporary_Unexpected, .subject = subject, .argument = std::string(names.tmp(tmp))});
  };
  for (const Block *block : fn.blocks)
    for (const TmpID param : block->params) report(block, param);
  for_each_ref(fn, [&](ProgramPoint point, Ref ref) {
    if (ref.is_tmp()) report(point, ref.tmp_id());
  });
  return ret;
}

VerifierError section_error(const Section &section, const Module &module) {
  return {.code = VerifierErrorCode::Section_Invalid, .argument = std::string(module.names.text(section.flags))};
}

// Returns an error for each symbol declared or defined more than once.
std::vector<VerifierError> symbol_errors(const Module &module) {
  std::vector<VerifierError> ret;
  std::unordered_map<bts::StringID, std::size_t, bts::handle_hash<bts::StringID>> counts;
  const auto add = [&](bts::StringID symbol) {
    if (++counts[symbol] == 2)
      ret.push_back({.code = VerifierErrorCode::Symbol_Redefined, .argument = std::string(module.names.text(symbol))});
  };
  for (const Declaration &declaration : module.declarations) add(declaration.name);
  for (const DataDefinition &data : module.data) add(data.name);
  for (const auto &fn : module.functions) add(fn->name);
  return ret;
}
} // namespace

const Block *block_of(const VerifierErrorSubject &subject) {
  if (const auto *point = std::get_if<ProgramPoint>(&subject)) return point->block;
  else if (const auto *block = std::get_if<const Block *>(&subject)) return *block;
  else return nullptr;
}

std::vector<VerifierError> verify(const Function &fn, const Module &module) {
  if (fn.blocks.empty()) return {{VerifierErrorCode::Block_Expected}};
  std::vector<VerifierError> ret;
  for (u32 i = 0; i < fn.blocks.size(); ++i)
    if (!fn.blocks[i]) ret.push_back({VerifierErrorCode::Block_Invalid});
    else if (fn.blocks[i]->id != i)
      ret.push_back({.code = VerifierErrorCode::BlockID_Invalid, .subject = fn.blocks[i]});
  // Return early, since later checks require non-null, correctly numbered blocks.
  if (!ret.empty()) return ret;
  const bool is_machine = is_machine_form(module.form);
  NameState names(fn, module);
  verify_signature(fn.signature, module, [&](VerifierErrorCode code, std::string_view argument) {
    ret.push_back({.code = code, .argument = std::string(argument)});
  });
  if (!is_valid(fn.section, module.names)) ret.push_back(section_error(fn.section, module));
  // Indexed by TmpID. The last block seen declaring the temporary as a parameter.
  std::vector<const Block *> param_blocks(fn.tmps.size());
  for (const Block *block : fn.blocks) {
    const auto report = [&](VerifierErrorCode code, std::optional<u32> ins, std::string_view argument = {}) {
      ret.push_back({.code = code, .subject = subject_at(block, ins), .argument = std::string(argument)});
    };
    for (const TmpID param : block->params)
      if (!fn.is_valid(Ref::tmp(param))) report(VerifierErrorCode::Value_Invalid, std::nullopt);
      else if (std::exchange(param_blocks[param.value], block) == block)
        report(VerifierErrorCode::Parameter_Duplicate, std::nullopt, names.tmp(param));
    if (block == fn.entry()) {
      // In the machine forms, the entry block copies the arguments from registers.
      const auto params = is_machine ? std::span<AbiParam>{} : fn.signature.params;
      if (block->params.size() != params.size())
        report(VerifierErrorCode::Parameter_Count, std::nullopt, names.block(block));
      else
        for (std::size_t i = 0; i < params.size(); ++i)
          if (fn.is_valid(Ref::tmp(block->params[i])) &&
              fn.tmps[block->params[i].value].cls != promoted_class(params[i].type, module.subtarget.layout))
            report(VerifierErrorCode::Parameter_Mismatch, std::nullopt, names.tmp(block->params[i]));
    }

    for (u32 i = 0; i < block->ins.size(); ++i) {
      const auto report_ins = [&](VerifierErrorCode code, std::string_view argument = {}) {
        report(code, i, argument);
      };
      if (!has_valid_refs(fn, block->ins[i])) report_ins(VerifierErrorCode::Value_Invalid);
      else {
        verify_ins(fn, module, names, block->ins[i], report_ins);
        if (block->ins[i].op.opcode == Opcode::Call) verify_call(fn, module, names, block->ins[i], report_ins);
      }
    }

    const Terminator &terminator = block->terminator;
    const auto terminator_index = static_cast<u32>(block->ins.size());
    if (terminator.op == TerminatorOp::None)
      report(VerifierErrorCode::Terminator_Expected, terminator_index, names.block(block));
    const bool valid_terminator = has_valid_refs(fn, terminator);
    if (!valid_terminator) report(VerifierErrorCode::Value_Invalid, terminator_index);
    else if (terminator.op == TerminatorOp::Ret && !is_machine &&
             static_cast<bool>(terminator.arg) != (fn.signature.result.type.bits != 0))
      report(VerifierErrorCode::Return_Mismatch, terminator_index);
    else if (terminator.op == TerminatorOp::Ret && terminator.arg &&
             !accepts_use(fn, terminator.arg, promoted_class(fn.signature.result.type, module.subtarget.layout)))
      report(VerifierErrorCode::ReturnValue_Mismatch, terminator_index, names.tmp(terminator.arg.tmp_id()));
    else if (terminator.op == TerminatorOp::Brif && !terminator.has_comparison() &&
             !(terminator.arg && is_integer_value(fn, terminator.arg)))
      report(VerifierErrorCode::Condition_Mismatch, terminator_index);
    else if (!has_only_used_fields(terminator, is_machine))
      report(VerifierErrorCode::Operand_Count, terminator_index, terminator_info(terminator.op).name);
    else if (terminator.has_comparison()) {
      const auto report_terminator = [&](VerifierErrorCode code, std::string_view argument = {}) {
        report(code, terminator_index, argument);
      };
      if (terminator.comparison.opcode != Opcode::Cmp)
        report_terminator(VerifierErrorCode::Operation_Invalid, opcode_info(terminator.comparison.opcode).name);
      else verify_operands(fn, module, names, terminator.comparison_ins(), report_terminator);
    } else if (const auto code = case_error(fn, terminator)) report(*code, terminator_index);
    for (const BlockCall &successor : terminator.successors) {
      const Block *to = successor.block;
      if (!fn.is_valid(to)) report(VerifierErrorCode::Block_Invalid, terminator_index);
      else if (to == fn.entry())
        report(VerifierErrorCode::EntrySuccessor_Unexpected, terminator_index, names.block(to));
      else if (successor.args.size() != to->params.size())
        report(VerifierErrorCode::Argument_Count, terminator_index, names.block(to));
      else if (valid_terminator)
        for (std::size_t i = 0; i < to->params.size(); ++i)
          // Skip an invalid parameter, since the parameter loop reports it for the successor.
          if (fn.is_valid(Ref::tmp(to->params[i])) &&
              !accepts_use(fn, successor.args[i], fn.tmps[to->params[i].value].cls))
            report(VerifierErrorCode::Argument_Mismatch, terminator_index, names.tmp(successor.args[i].tmp_id()));
    }
  }
  // An invalid terminator can make other blocks unreachable, so check reachability only in an otherwise valid function.
  if (!ret.empty()) return ret;
  const bts::DynamicBitset reachable = find_reachable_blocks(fn);
  for (const Block *block : fn.blocks)
    if (!reachable.test(block->id))
      ret.push_back({VerifierErrorCode::Block_Unreachable, block, std::string(names.block(block))});
  return ret;
}

std::vector<VerifierError> verify(const DataDefinition &data, const Module &module) {
  std::vector<VerifierError> ret;
  if (!is_valid(data.section, module.names)) ret.push_back(section_error(data.section, module));
  const DataType pointer = pointer_type(module.subtarget.layout);
  for (u32 i = 0; i < data.items.size(); ++i) {
    const auto *item = std::get_if<DataValue>(&data.items[i]);
    const auto *address = item ? std::get_if<SymbolAddress>(&item->value.value) : nullptr;
    if (item && !is_valid(item->type))
      ret.push_back(
          {.code = VerifierErrorCode::DataType_Invalid, .subject = DataItemSite{i}, .argument = to_string(item->type)});
    else if (address && item->type != pointer)
      ret.push_back({.code = VerifierErrorCode::DataType_Mismatch,
                     .subject = DataItemSite{i},
                     .argument = std::string(module.names.text(address->symbol))});
  }
  return ret;
}

std::vector<VerifierError> verify(TypeID type, const Module &module) {
  std::vector<VerifierError> ret;
  if (!type || type.value >= module.types.size()) throw std::logic_error("verify: the type is not in the module");
  const std::span<const Field> fields = module.types[type.value].fields;
  for (u32 i = 0; i < fields.size(); ++i) {
    const auto report = [&](VerifierErrorCode code, std::string argument) {
      ret.push_back({.code = code, .subject = FieldSite{i}, .argument = std::move(argument)});
    };
    if (const auto *data = std::get_if<DataType>(&fields[i].type)) {
      if (!is_valid(*data) || (data->encoding != Encoding::Bits && data->encoding != Encoding::Float))
        report(VerifierErrorCode::DataType_Invalid, to_string(*data));
    } else if (const TypeID used = std::get<TypeID>(fields[i].type); !used || used.value >= type.value)
      report(VerifierErrorCode::FieldType_Invalid, std::to_string(i));
    if (fields[i].count == 0) report(VerifierErrorCode::Field_Count, std::to_string(i));
  }
  return ret;
}

std::vector<VerifierError> verify_definitions(const Function &fn, const Module &module) {
  NameState names(fn, module);
  return definition_errors(fn, names, UseDefLists(fn));
}

std::vector<VerifierError> verify_ssa(const Function &fn, const Module &module) {
  const ControlFlowGraph cfg(fn);
  const DominatorTree tree(fn, cfg);
  const UseDefLists lists(fn);
  NameState names(fn, module);
  std::vector<VerifierError> ret = definition_errors(fn, names, lists);
  for (u32 i = 1; i < fn.tmps.size(); ++i) {
    const TmpID tmp{i};
    if (lists.def_count(tmp) != 1) continue;
    const Block *def = lists.def_block(tmp);
    const auto index = def_index(lists, tmp);
    for (const Use &use : lists.uses(tmp))
      // A parameter's index is empty, which compares less than every index.
      if (use.point.block == def ? use.point.index <= index : !tree.dominates(def, use.point.block))
        ret.push_back({.code = VerifierErrorCode::Use_NotDominated,
                       .subject = use.point,
                       .argument = std::string(names.tmp(tmp))});
  }
  return ret;
}

std::vector<VerifierError> verify_out_of_ssa(const Function &fn, const Module &module) {
  NameState names(fn, module);
  std::vector<VerifierError> ret;
  for (const Block *block : fn.blocks) {
    if (block != fn.entry())
      for (const TmpID param : block->params)
        ret.push_back({.code = VerifierErrorCode::Parameter_Unexpected,
                       .subject = block,
                       .argument = std::string(names.tmp(param))});
    for (u32 i = 0; i < block->ins.size(); ++i)
      if (block->ins[i].op.opcode == Opcode::Alloc && !is_static_alloc(fn, *block, block->ins[i]))
        ret.push_back({.code = VerifierErrorCode::Alloc_Dynamic, .subject = ProgramPoint{block, i}});
  }
  return ret;
}

std::vector<VerifierError> verify_form(const Function &fn, const Module &module) {
  NameState names(fn, module);
  std::vector<VerifierError> ret;
  if (module.form == TACForm::OutOfSSA) ret = verify_out_of_ssa(fn, module);
  else if (module.form == TACForm::NoVRegs) ret = temporary_errors(fn, names);
  else if (module.form == TACForm::NonStrictSSA) ret = verify_definitions(fn, module);
  else if (module.form == TACForm::SSA || module.form == TACForm::MachineSSA) ret = verify_ssa(fn, module);
  if (is_machine_form(module.form)) return ret;
  const auto machine_operands = machine_operand_errors(fn);
  ret.insert(ret.end(), machine_operands.begin(), machine_operands.end());
  if (module.form == TACForm::OutOfSSA) return ret;
  for (const Block *block : fn.blocks)
    if (block->terminator.has_comparison())
      ret.push_back({VerifierErrorCode::Comparison_Unexpected, subject_at(block, static_cast<u32>(block->ins.size()))});
  return ret;
}

std::vector<VerifierError> verify(const Module &module) {
  std::vector<VerifierError> ret;
  const auto append = [&](const std::vector<VerifierError> &errors) {
    ret.insert(ret.end(), errors.begin(), errors.end());
  };
  for (u32 i = 1; i < module.types.size(); ++i) append(verify(TypeID{i}, module));
  for (const DataDefinition &data : module.data) append(verify(data, module));
  for (const auto &fn : module.functions) {
    const auto errors = verify(*fn, module);
    append(errors.empty() ? verify_form(*fn, module) : errors);
  }
  append(symbol_errors(module));
  return ret;
}

std::string to_string(VerifierErrorCode code, std::string_view argument) {
  switch (code) {
  case VerifierErrorCode::Block_Invalid: return "a block is null, or a successor is not a block of the function";
  case VerifierErrorCode::BlockID_Invalid: return "a block's number is not its position in the function";
  case VerifierErrorCode::Block_Unreachable: return fmt::format("no path from the entry block reaches ^{}", argument);
  case VerifierErrorCode::Value_Invalid: return "a value reference is invalid";
  case VerifierErrorCode::EntrySuccessor_Unexpected:
    return fmt::format("the entry block ^{} cannot be a successor", argument);
  case VerifierErrorCode::Argument_Count: return fmt::format("wrong number of arguments for ^{}", argument);
  case VerifierErrorCode::Return_Mismatch: return "a ret must have a value if and only if the function has a result";
  case VerifierErrorCode::Block_Expected: return "a function must have a block";
  case VerifierErrorCode::Terminator_Expected: return fmt::format("block ^{} has no terminator", argument);
  case VerifierErrorCode::Parameter_Count: return fmt::format("wrong number of parameters for ^{}", argument);
  case VerifierErrorCode::Parameter_Mismatch:
    return fmt::format("the class of parameter %{} does not match the signature", argument);
  case VerifierErrorCode::Parameter_Duplicate: return fmt::format("redefinition of parameter %{}", argument);
  case VerifierErrorCode::CallSite_Invalid: return "a call's second operand is not a call site of the function";
  case VerifierErrorCode::CallArgument_Count: return "a call needs one argument for each parameter of its signature";
  case VerifierErrorCode::CallArgument_Mismatch:
    return fmt::format("the class of argument %{} does not match the signature", argument);
  case VerifierErrorCode::CallResult_Mismatch: return "the class of a call's result does not match the signature";
  case VerifierErrorCode::DataType_Invalid:
    return fmt::format("a data item, parameter, result or field has the invalid type {}", argument);
  case VerifierErrorCode::DataType_Mismatch:
    return fmt::format("the address of @{} needs the signless integer type as wide as a pointer", argument);
  case VerifierErrorCode::Aggregate_Expected: return "a byval parameter has no aggregate type";
  case VerifierErrorCode::Aggregate_Invalid:
    return fmt::format("a parameter or result has the aggregate type number {}, which the module does not define",
                       argument);
  case VerifierErrorCode::Aggregate_Mismatch:
    return fmt::format(
        "an aggregate parameter or result has the type {}, not the signless integer type as wide as a pointer",
        argument);
  case VerifierErrorCode::FieldType_Invalid:
    return fmt::format("field {} uses a type that is absent or does not precede the aggregate type", argument);
  case VerifierErrorCode::Field_Count: return fmt::format("field {} has no elements", argument);
  case VerifierErrorCode::Operation_Invalid: return fmt::format("wrong class or data type for {}", argument);
  case VerifierErrorCode::Operand_Count: return fmt::format("wrong number of operands for {}", argument);
  case VerifierErrorCode::Result_Count: return fmt::format("wrong number of results for {}", argument);
  case VerifierErrorCode::Class_Mismatch: return fmt::format("temporary %{} is given two classes", argument);
  case VerifierErrorCode::Operand_Mismatch:
    return fmt::format("the class of operand %{} does not match the operation", argument);
  case VerifierErrorCode::Argument_Mismatch:
    return fmt::format("the class of argument %{} does not match the parameter", argument);
  case VerifierErrorCode::ReturnValue_Mismatch:
    return fmt::format("the class of ret value %{} does not match the signature", argument);
  case VerifierErrorCode::Condition_Mismatch: return "the condition of a brif must be an integer";
  case VerifierErrorCode::SwitchValue_Mismatch: return "the value of a switch must be an integer temporary";
  case VerifierErrorCode::CaseValue_Invalid: return "a switch case value does not fit the class of the switched value";
  case VerifierErrorCode::CaseValue_Duplicate:
    return "two switch case values are equal in the class of the switched value";
  case VerifierErrorCode::Definition_Duplicate: return fmt::format("temporary %{} is defined more than once", argument);
  case VerifierErrorCode::Value_Undefined: return fmt::format("temporary %{} is used but never defined", argument);
  case VerifierErrorCode::Use_NotDominated:
    return fmt::format("the definition of %{} does not dominate a use", argument);
  case VerifierErrorCode::Comparison_Unexpected:
    return "a comparison in a brif requires out-of-SSA form or a machine form";
  case VerifierErrorCode::MachineOperand_Unexpected:
    return "a register, stack slot or memory operand requires a machine form";
  case VerifierErrorCode::Temporary_Unexpected:
    return fmt::format("temporary %{} is not allowed in form no_vregs", argument);
  case VerifierErrorCode::Parameter_Unexpected:
    return fmt::format("parameter %{} is outside the entry block", argument);
  case VerifierErrorCode::Alloc_Dynamic:
    return "in out-of-SSA form, an alloc must be in the entry block and have a non-negative constant size";
  case VerifierErrorCode::Symbol_Redefined: return fmt::format("redefinition of symbol @{}", argument);
  case VerifierErrorCode::Section_Invalid:
    return fmt::format("the section flags \"{}\" need a section and may use only the letters r, w, x and z", argument);
  }
  throw std::logic_error("to_string: VerifierErrorCode out of range");
}

} // namespace pepp::tc::tac
