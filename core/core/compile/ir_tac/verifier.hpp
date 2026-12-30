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
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// A rule broken by a Module or one of its definitions.
enum class VerifierErrorCode : u8 {
  Block_Invalid,
  BlockID_Invalid,
  Block_Unreachable, // Argument is the block's name without its sigil.
  // An operand, result, argument or parameter is out of range or of the wrong kind.
  Value_Invalid,
  // For the next two, the argument is the successor's name without its sigil.
  EntrySuccessor_Unexpected,
  Argument_Count,
  Return_Mismatch,
  Block_Expected,
  Terminator_Expected, // Argument is the block's name without its sigil.
  // Only for the entry block, whose parameter count must match the signature's. Argument is the block's name without
  // its sigil.
  Parameter_Count,
  // An entry block parameter's class is not the promoted_class() of its signature type. Argument is the parameter's
  // name without its sigil.
  Parameter_Mismatch,
  Parameter_Duplicate, // Argument is the parameter's name without its sigil.
  // Only for a missing second operand, since any other invalid one is Value_Invalid.
  CallSite_Invalid,
  CallArgument_Count,
  // A Call argument's class is not the promoted_class() of its parameter's type. Argument is the temporary's name
  // without its sigil.
  CallArgument_Mismatch,
  // A Call's result class differs from the promoted_class() of its signature type.
  CallResult_Mismatch,
  DataType_Invalid,  // Argument is the type's text form. The subject is a FieldSite for a field.
  DataType_Mismatch, // Argument is the symbol's name without its sigil.
  // The next three codes report a rule broken by the aggregate type of a parameter or result in a signature.
  Aggregate_Expected, // A StructArgument has no aggregate.
  Aggregate_Invalid,  // The aggregate is not a type of the module. Argument is its index.
  // The data type is not the signless integer type as wide as a pointer. Argument is the type's text form.
  Aggregate_Mismatch,
  // For the next two, the subject is a FieldSite and the argument is the field's index.
  FieldType_Invalid, // A field uses a type that is absent or does not precede the aggregate type.
  Field_Count,       // A field has no elements.
  // For the next three, the argument is the operation's name.
  Operation_Invalid,
  Operand_Count,
  Result_Count,
  // The result temporary differs in class from its instruction. Argument is the result's name without its sigil.
  Class_Mismatch,
  // For the next two, the argument is the temporary's name without its sigil.
  Operand_Mismatch,
  Argument_Mismatch,
  // A ret temporary's class is not the result type's promoted_class(). Argument is the temporary's name without its
  // sigil.
  ReturnValue_Mismatch,
  // verify() also reports this code for a brif without a condition.
  Condition_Mismatch,
  // A switch's value is not an integer temporary.
  SwitchValue_Mismatch,
  // A switch case value does not fit the class of the switched value.
  CaseValue_Invalid,
  // Two case values of a switch are equal in the class of the switched value.
  CaseValue_Duplicate,
  // For the next three, the argument is the temporary's name without its sigil.
  Definition_Duplicate,
  Value_Undefined,
  Use_NotDominated,
  // Only verify_form() reports the next three codes.
  Comparison_Unexpected,
  // A function outside the machine forms has a register, stack slot or memory operand.
  MachineOperand_Unexpected,
  // Form no_vregs has a temporary or a block parameter. Argument is the temporary's name without its sigil.
  Temporary_Unexpected,
  // Only verify_out_of_ssa() reports this code. The argument is the parameter's name without its sigil.
  Parameter_Unexpected,
  // Only verify_out_of_ssa() reports this code, for a non-static alloc.
  Alloc_Dynamic,
  // A Module declares or defines a symbol more than once. Argument is the symbol without its sigil.
  Symbol_Redefined,
  // The Section of a function or data definition fails is_valid(). Argument is its flags.
  Section_Invalid,
};

struct DataItemSite {
  // An index into DataDefinition::items.
  u32 index = 0;
  bool operator==(const DataItemSite &) const = default;
};

struct FieldSite {
  // An index into AggregateType::fields.
  u32 index = 0;
  bool operator==(const FieldSite &) const = default;
};

// What breaks a rule. A Block stands for itself or its parameters, depending on the code. std::monostate stands for a
// function, signature, section or symbol.
using VerifierErrorSubject = std::variant<std::monostate, const Block *, ProgramPoint, DataItemSite, FieldSite>;

// Where a Module or one of its definitions breaks a rule.
struct VerifierError {
  VerifierErrorCode code;
  VerifierErrorSubject subject = {};
  // The name or type quoted by the message, without a sigil, or empty.
  std::string argument = {};
};

// Returns the block of a ProgramPoint or Block subject, or null for other subjects.
const Block *block_of(const VerifierErrorSubject &subject);

// The Module must hold the function's names. Errors of the signature and section come before those of the blocks.
std::vector<VerifierError> verify(const Function &fn, const Module &module);
// Returns the errors of the section, then of each item in order. The Module must hold the definition's names.
std::vector<VerifierError> verify(const DataDefinition &data, const Module &module);
// Returns the errors of an entry of Module::types in field order. A field may use only the types before the entry.
std::vector<VerifierError> verify(TypeID type, const Module &module);
// Returns an error for each repeated definition and undefined use, in TmpID order. The function must pass verify().
std::vector<VerifierError> verify_definitions(const Function &fn, const Module &module);
// Returns the errors of verify_definitions(), then the dominance errors. The function must pass verify().
std::vector<VerifierError> verify_ssa(const Function &fn, const Module &module);
// Returns the errors under TACForm::OutOfSSA, in block order. The function must pass verify().
std::vector<VerifierError> verify_out_of_ssa(const Function &fn, const Module &module);
// Returns the function's errors under Module::form. The function must pass verify().
std::vector<VerifierError> verify_form(const Function &fn, const Module &module);
// Returns the errors of each type, data definition and function, then of repeated symbols. To learn which definition
// an error is in, call the overload for that definition.
std::vector<VerifierError> verify(const Module &module);
std::string to_string(VerifierErrorCode code, std::string_view argument = {});

} // namespace pepp::tc::tac
