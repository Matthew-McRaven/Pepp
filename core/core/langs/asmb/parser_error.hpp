/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/compile/diagnostic/parse_error.hpp"
#include "core/integers.h"

namespace pepp::tc::asmb {

enum class NullaryError : u8 {
  Argument_Missing,
  Argument_ExpectedInteger,
  Argument_ExpectedIdentifier,
  Argument_ExpectedHex,
  Argument_ExpectedString,
  Argument_SymbolicEquate,
  Section_StringName,
  Section_TwoArgs,
  Section_StringFlags,
  SymbolDeclaration_Required,
  SymbolDeclaration_Forbidden,
  Token_MissingComma,
  Token_MissingNewline,
  Conditional_UnmatchedEndif,
  Conditional_UnmatchedElseif,
  Conditional_UnmatchedElse,
  Conditional_MultipleElse,
  Conditional_Unterminated,
  Conditional_NotConstant,
  Macro_Unterminated,
  Macro_UnmatchedEndm,
  Macro_ExcessiveRecursion,
  File_NumberZero,
  File_NumberReassigned,
  Loc_UnassignedFile,
  Loc_InMacro,
  // Pep only
  Operand_Missing,
  Argument_Exceeded2Bytes,
  Argument_ExpectedPowerOfTwo,
  AddressingMode_Required,
  AddressingMode_Invalid,
  AddressingMode_Missing,
  SymbolDeclaration_TooLong,
  // RISC-V only
  Alignment_NotPowerOfTwo,
  Alignment_TooLarge,
  Argument_Exceeded4Bytes,
  Operand_ExpectedRD,
  Operand_ExpectedRS1,
  Operand_ExpectedRS2,
  Operand_ExpectedIdentNumeric,
  Operand_ExpectedImm,
  Operand_ExpectedFenceOrdering,
  Section_MissingName,
};
enum class UnaryError : u8 {
  Token_Invalid,
  Directive_Invalid,
  Expression_Invalid, // Argument is the expression parser's message.
  Macro_Redefinition,
  Macro_WrongArgumentCount,
  // Pep only
  Mnemonic_Invalid,
  AddressingMode_InvalidForMnemonic,
  // RISC-V only
  Attribute_InvalidArch, // Argument is the whole message.
  Attribute_UnknownName,
  Directive_UserError, // Argument is the whole message.
  Equate_DefinitionLoop,
  Operand_Mismatch, // Argument is the whole message.
  Option_Unsupported,
  Section_ThreadLocal,
  Section_UnknownFlag,
  Section_UnknownType,
  Symbol_UnknownType,
};
using ParseErrorCode = std::variant<NullaryError, UnaryError>;

std::string to_string(NullaryError err);
std::string to_string(UnaryError err, std::string_view arg);
std::string to_string(const ParseErrorCode &code, std::string_view arg);

using ParseError = pepp::tc::ParseError<ParseErrorCode>;

} // namespace pepp::tc::asmb
