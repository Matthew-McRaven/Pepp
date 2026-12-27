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
  case NullaryError::Argument_Missing: return "Expected an argument";
  case NullaryError::Argument_ExpectedInteger: return "Argument must be an integer";
  case NullaryError::Argument_ExpectedIdentifier: return "Argument must be an identifier";
  case NullaryError::Argument_ExpectedHex: return "Argument must be a hexadecimal integer";
  case NullaryError::Argument_ExpectedString: return "Argument must be a string";
  case NullaryError::Argument_SymbolicEquate: return "An .EQUATE must be constant or previously-EQUATE'd symbol";
  case NullaryError::Section_StringName: return ".SECTION name must be a string";
  case NullaryError::Section_TwoArgs: return ".SECTION requires two arguments";
  case NullaryError::Section_StringFlags: return ".SECTION flags must be a string";
  case NullaryError::SymbolDeclaration_Required: return "Requires a symbol declaration";
  case NullaryError::SymbolDeclaration_Forbidden: return "Does not allow a symbol declaration";
  case NullaryError::Token_MissingNewline: return "Expected \\n";
  case NullaryError::Conditional_UnmatchedEndif: return "Unmatched .ENDIF directive";
  case NullaryError::Conditional_UnmatchedElseif: return "Unmatched .ELSEIF directive";
  case NullaryError::Conditional_UnmatchedElse: return "Unmatched .ELSE directive";
  case NullaryError::Conditional_MultipleElse: return "Multiple .ELSE directives in the same conditional";
  case NullaryError::Conditional_Unterminated: return "Unterminated conditional directive";
  case NullaryError::Conditional_NotConstant: return "A conditional must be constant or previously-EQUATE'd symbol";
  case NullaryError::Macro_Unterminated: return "Unterminated macro definition";
  case NullaryError::Macro_UnmatchedEndm: return "Unmatched .ENDM directive";
  case NullaryError::Macro_ExcessiveRecursion: return "Macro expansion exceeded maximum recursion depth";
  case NullaryError::Argument_Exceeded2Bytes: return "Argument must fit in two bytes";
  case NullaryError::Argument_ExpectedPowerOfTwo: return "Argument must be (1|2|4|8)";
  case NullaryError::AddressingMode_Required: return "Addressing mode required for this instruction";
  case NullaryError::AddressingMode_Invalid: return "Invalid addressing mode";
  case NullaryError::AddressingMode_Missing: return "Expected addressing mode";
  case NullaryError::SymbolDeclaration_TooLong: return "Symbol declaration too long";
  case NullaryError::Argument_Exceeded4Bytes: return "Argument exceeds 4 bytes";
  case NullaryError::Argument_ExpectedRD: return "Expected register rd";
  case NullaryError::Argument_ExpectedRS1: return "Expected register rs1";
  case NullaryError::Argument_ExpectedRS2: return "Expected register rs2";
  case NullaryError::Argument_ExpectedIdentNumeric: return "Expected identifier or numeric argument";
  case NullaryError::Argument_ExpectedImm: return "Expected immediate operand";
  case NullaryError::Argument_ExpectedFenceOrdering: return "Expected fence ordering of 'iorw' or '0'";
  case NullaryError::Token_MissingComma: return "Expected ','";
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::asmb::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Token_Invalid: return fmt::format("Unrecognized token: {}", arg);
  case UnaryError::Dot_Invalid: return fmt::format("Invalid pseudo-operation \"{}\".", arg);
  case UnaryError::Expression_Invalid: return fmt::format("Invalid expression: {}", arg);
  case UnaryError::Macro_Redefinition: return fmt::format("Redefinition of macro \"{}\".", arg);
  case UnaryError::Macro_WrongArgumentCount: return fmt::format("Wrong number of arguments to macro \"{}\".", arg);
  case UnaryError::Mnemonic_Invalid: return fmt::format("Invalid mnemonic \"{}\".", arg);
  case UnaryError::AddressingMode_InvalidForMnemonic:
    return fmt::format("Illegal addressing mode \"{}\" for this instruction", arg);
  case UnaryError::Dot_UserError: return std::string{arg};
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::asmb::to_string(const ParserErrorCode &code, std::string_view arg) {
  if (const auto *nullary = std::get_if<NullaryError>(&code)) return to_string(*nullary);
  return to_string(std::get<UnaryError>(code), arg);
}
