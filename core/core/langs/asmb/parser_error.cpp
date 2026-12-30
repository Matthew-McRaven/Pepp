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
#include "core/langs/asmb/parser_error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

std::string pepp::tc::asmb::to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Argument_Missing: return "expected an argument";
  case NullaryError::Argument_ExpectedInteger: return "argument must be an integer";
  case NullaryError::Argument_ExpectedIdentifier: return "argument must be an identifier";
  case NullaryError::Argument_ExpectedHex: return "argument must be a hexadecimal integer";
  case NullaryError::Argument_ExpectedString: return "argument must be a string";
  case NullaryError::Argument_SymbolicEquate: return "an .EQUATE must be constant or previously-EQUATE'd symbol";
  case NullaryError::Section_StringName: return ".SECTION name must be a string";
  case NullaryError::Section_TwoArgs: return ".SECTION requires two arguments";
  case NullaryError::Section_StringFlags: return ".SECTION flags must be a string";
  case NullaryError::SymbolDeclaration_Required: return "requires a symbol declaration";
  case NullaryError::SymbolDeclaration_Forbidden: return "does not allow a symbol declaration";
  case NullaryError::Token_MissingNewline: return "expected a newline";
  case NullaryError::Conditional_UnmatchedEndif: return "unmatched .ENDIF directive";
  case NullaryError::Conditional_UnmatchedElseif: return "unmatched .ELSEIF directive";
  case NullaryError::Conditional_UnmatchedElse: return "unmatched .ELSE directive";
  case NullaryError::Conditional_MultipleElse: return "multiple .ELSE directives in the same conditional";
  case NullaryError::Conditional_Unterminated: return "unterminated conditional directive";
  case NullaryError::Conditional_NotConstant: return "a conditional must be constant or previously-EQUATE'd symbol";
  case NullaryError::Macro_Unterminated: return "unterminated macro definition";
  case NullaryError::Macro_UnmatchedEndm: return "unmatched .ENDM directive";
  case NullaryError::Macro_ExcessiveRecursion: return "macro expansion exceeded maximum recursion depth";
  case NullaryError::File_NumberZero: return "file number must be at least 1";
  case NullaryError::File_NumberReassigned: return "file number is already assigned to a different file";
  case NullaryError::Loc_UnassignedFile: return "no .FILE directive assigned this file number";
  case NullaryError::Loc_InMacro: return "a macro cannot contain a .LOC directive";
  case NullaryError::Operand_Missing: return "expected an operand";
  case NullaryError::Argument_Exceeded2Bytes: return "argument must fit in two bytes";
  case NullaryError::Argument_ExpectedPowerOfTwo: return "argument must be a power of two from 1 to 32768";
  case NullaryError::AddressingMode_Required: return "addressing mode required for this instruction";
  case NullaryError::AddressingMode_Invalid: return "invalid addressing mode";
  case NullaryError::AddressingMode_Missing: return "expected addressing mode";
  case NullaryError::SymbolDeclaration_TooLong: return "symbol declaration too long";
  case NullaryError::Alignment_NotPowerOfTwo: return "alignment must be a power of two";
  case NullaryError::Alignment_TooLarge: return "alignment must be at most 2^31";
  case NullaryError::Argument_Exceeded4Bytes: return "argument exceeds 4 bytes";
  case NullaryError::Operand_ExpectedRD: return "expected register rd";
  case NullaryError::Operand_ExpectedRS1: return "expected register rs1";
  case NullaryError::Operand_ExpectedRS2: return "expected register rs2";
  case NullaryError::Operand_ExpectedIdentNumeric: return "expected identifier or numeric operand";
  case NullaryError::Operand_ExpectedImm: return "expected immediate operand";
  case NullaryError::Operand_ExpectedFenceOrdering: return "expected fence ordering of 'iorw' or '0'";
  case NullaryError::Section_MissingName: return "expected a section name";
  case NullaryError::Token_MissingComma: return "expected ','";
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::asmb::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Token_Invalid: return fmt::format("unrecognized token: {}", arg);
  case UnaryError::Directive_Invalid: return fmt::format("invalid directive \"{}\"", arg);
  case UnaryError::Equate_DefinitionLoop: return fmt::format("symbol definition loop encountered at {}", arg);
  case UnaryError::Expression_Invalid: return fmt::format("invalid expression: {}", arg);
  case UnaryError::Macro_Redefinition: return fmt::format("redefinition of macro \"{}\"", arg);
  case UnaryError::Macro_WrongArgumentCount: return fmt::format("wrong number of arguments to macro \"{}\"", arg);
  case UnaryError::Mnemonic_Invalid: return fmt::format("invalid mnemonic \"{}\"", arg);
  case UnaryError::AddressingMode_InvalidForMnemonic:
    return fmt::format("invalid addressing mode \"{}\" for this instruction", arg);
  case UnaryError::Attribute_InvalidArch: [[fallthrough]];
  case UnaryError::Operand_Mismatch: [[fallthrough]];
  case UnaryError::Directive_UserError: return std::string{arg};
  case UnaryError::Attribute_UnknownName: return fmt::format("unrecognized attribute name: {}", arg);
  case UnaryError::Option_Unsupported: return fmt::format("unsupported .option directive: {}", arg);
  case UnaryError::Section_ThreadLocal: return fmt::format("thread-local section {} is not supported", arg);
  case UnaryError::Section_UnknownFlag: return fmt::format("unrecognized .section flag: {}", arg);
  case UnaryError::Section_UnknownType: return fmt::format("unrecognized section type: {}", arg);
  case UnaryError::Symbol_UnknownType: return fmt::format("unrecognized symbol type: {}", arg);
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::asmb::to_string(const ParserErrorCode &code, std::string_view arg) {
  if (const auto *nullary = std::get_if<NullaryError>(&code)) return to_string(*nullary);
  return to_string(std::get<UnaryError>(code), arg);
}
