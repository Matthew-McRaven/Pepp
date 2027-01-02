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
#include "core/compile/diagnostic/parse_error.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

enum class NullaryError : u8 {
  Name_Expected,
  Symbol_Expected,
  Value_Expected,
  Block_Expected,
  Operand_Expected,
  Terminator_Expected,
  Type_Expected,
  Class_Expected,
  String_Expected,
  Offset_Expected,
  Operation_Expected,
  Type_Count,
  Result_Mismatch,
  Alignment_Expected,
  Size_Expected,
  LineColumn_Expected,
  Target_Misplaced,
  Form_Misplaced,
  Global_Expected,
  Length_Expected,
  Constant_Expected,
  Type_TooLarge,
  FieldType_Expected,
  Aggregate_Expected,
  SlotBytes_Expected,
};
enum class UnaryError : u8 {
  Token_Expected,  // Argument is the missing token's characters.
  Token_Invalid,   // Argument is the token's representation.
  Target_Unknown,  // Argument is the target's name.
  Form_Unknown,    // Argument is the form's name.
  Length_Mismatch, // Argument is the declared length.
  // For the next two, the argument is the type's name without its sigil.
  Type_Unknown,
  Type_Redefined,
  // For the next two, the argument is the key.
  Attribute_Unknown,
  Attribute_Duplicate,
  // For the next two, the argument is the operation's name with any suffix.
  Operation_Unknown,
  Suffix_Invalid,
  // For the next two, the argument is the block's name without its sigil.
  Block_Redefined,
  Block_Undefined,
  DollarId_Unknown, // Argument is the dollar-id without its sigil.
  // For the next two, the argument is the operand's text without any sigil.
  Literal_OutOfRange,
  Operand_Class,
};

// A VerifierErrorCode reports a rule checked by both the parser and verify().
using ParseErrorCode = std::variant<NullaryError, UnaryError, VerifierErrorCode>;

std::string to_string(NullaryError err);
std::string to_string(UnaryError err, std::string_view arg);
std::string to_string(const ParseErrorCode &code, std::string_view arg);

using ParseError = pepp::tc::ParseError<ParseErrorCode>;

} // namespace pepp::tc::tac
