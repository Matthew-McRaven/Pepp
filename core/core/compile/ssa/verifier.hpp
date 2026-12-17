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

#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// A rule broken by a function or data definition.
enum class VerifierErrorCode : u8 {
  // A jump target is not a block of the function.
  Block_Invalid,
  // An operand, result, argument or parameter is out of range or of the wrong kind.
  Value_Invalid,
  // For the next two, the argument is the target's name without its sigil.
  Start_Targeted,
  // A jump passes more or fewer arguments than its target has parameters.
  Argument_Count,
  // A ret has a value but its function has no result, or the reverse.
  Return_Mismatch,
  // The function has no block.
  Block_Expected,
  // A block has no jump.
  Jump_Expected,
  // The start block has more or fewer parameters than the signature.
  Parameter_Count,
  // For the next two, the argument is the parameter's name without its sigil.
  // A start block parameter's class differs from the promoted_class() of its signature type.
  Parameter_Mismatch,
  // A block lists one temporary twice in its parameters.
  Parameter_Repeated,
  // A Call has no call site.
  CallSite_Invalid,
  // A call site has more or fewer arguments than its signature has parameters.
  CallArgument_Count,
  // A temporary passed to a Call differs in class from the promoted_class() of its parameter's type. The error quotes
  // the temporary's name without its sigil.
  CallArgument_Mismatch,
  // A Call's result class differs from the promoted_class() of its signature type.
  CallResult_Mismatch,
  // A data item, parameter or result has a type that fails is_valid(). The error quotes the type.
  DataType_Invalid,
  // A data item holds a symbol's address but lacks the i type as wide as a pointer. The error quotes the symbol's name
  // without its sigil.
  DataType_Mismatch,
  // For the next three, the argument is the operation's name.
  // An operation rejects the class or data type of its instruction, or a predicate does not apply to that type.
  Operation_Invalid,
  // An instruction lacks an operand or has an extra one.
  Operand_Count,
  // An instruction lacks a required result or has an extra one.
  Result_Count,
  // An instruction's class differs from the class of its result. The error quotes the result's name without its sigil.
  Class_Mismatch,
  // For the next three, the argument is the temporary's name without its sigil.
  // A temporary operand's class differs from the operand_class() of its OperandConstraint.
  Operand_Mismatch,
  // A temporary passed by a jump differs in class from its parameter.
  Argument_Mismatch,
  // A temporary returned by a ret differs in class from the promoted_class() of the signature's result type.
  ReturnValue_Mismatch,
  // A brif lacks a condition or tests a floating-point value.
  Condition_Mismatch,
};

// The position of an instruction or jump.
struct InsSite {
  const Block *block = nullptr;
  // An index into block->ins. The jump has the index block->ins.size().
  u32 index = 0;
};

struct DataItemSite {
  // An index into DataDefinition::items.
  u32 index = 0;
};

// What breaks a rule. A Block stands for its parameters, and std::monostate for the function or its signature.
using VerifierErrorSubject = std::variant<std::monostate, const Block *, InsSite, DataItemSite>;

// Where a function or data definition breaks a rule.
struct VerifierError {
  VerifierErrorCode code;
  VerifierErrorSubject subject = {};
  // The name or type quoted by the message, or empty.
  std::string argument = {};
};

// Returns the function's errors in block order, after those of its signature. The Module must hold the function's
// names.
std::vector<VerifierError> verify(const Function &fn, const Module &module);
// Returns the definition's errors in item order. The Module must hold the definition's names.
std::vector<VerifierError> verify(const DataDefinition &data, const Module &module);
std::string to_string(VerifierErrorCode code, std::string_view argument = {});

} // namespace pepp::tc::ssa
