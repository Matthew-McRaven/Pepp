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
#include <stdexcept>
#include <string>
#include <string_view>
#include "core/compile/source/source_table.hpp"

namespace pepp::tc::ssa {

class ParserError final : public std::logic_error {
public:
  enum class NullaryError {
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
    Field_Type_Expected,
    Aggregate_Expected,
  };
  enum class UnaryError {
    Token_Expected,   // Argument is the missing token's characters.
    Token_Invalid,    // Argument is the token's representation.
    Target_Unknown,   // Argument is the target's name.
    Form_Unknown,     // Argument is the form's name.
    Symbol_Redefined, // Argument is the symbol without its sigil.
    Length_Mismatch,  // Argument is the declared length.
    // For the next two, the argument is the type's name without its sigil.
    Type_Unknown,
    Type_Redefined,
    Byval_Type, // Argument is the i type as wide as a pointer.
    // For the next two, the argument is the key.
    Attribute_Unknown,
    Attribute_Repeated,
    // For the next three, the argument is the operation's name with any suffix.
    Operation_Unknown,
    Suffix_Invalid,
    Operand_Count,
    // For the next four, the argument is a block or value name without its sigil.
    Block_Redefined,
    Block_Undefined,
    Value_Undefined,
    Class_Mismatch,
    // For the next two, the argument is the constant's text without any sigil.
    Literal_OutOfRange,
    Constant_Class,
  };

  static std::string to_string(NullaryError err);
  static std::string to_string(UnaryError err, std::string_view arg);
  ParserError(NullaryError err, support::SourceLocation loc);
  ParserError(UnaryError err, std::string_view arg, support::SourceLocation loc);
  const support::SourceLocation loc;
};

} // namespace pepp::tc::ssa
