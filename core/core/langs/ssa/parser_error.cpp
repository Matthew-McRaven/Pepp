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
#include "core/langs/ssa/parser_error.hpp"
#include "fmt/format.h"

namespace pepp::tc::ssa {

std::string ParserError::to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Name_Expected: return "Expected a name";
  case NullaryError::Symbol_Expected: return "Expected a symbol (e.g., @main)";
  case NullaryError::Value_Expected: return "Expected a value (e.g., %x)";
  case NullaryError::Block_Expected: return "Expected a block (e.g., ^start)";
  case NullaryError::Operand_Expected: return "Expected an operand";
  case NullaryError::Terminator_Expected: return "Expected a terminator";
  case NullaryError::Type_Expected: return "Expected a data type (e.g., s8)";
  case NullaryError::Class_Expected: return "Expected a value class (e.g., i16)";
  case NullaryError::String_Expected: return "Expected a string";
  case NullaryError::Offset_Expected: return "Expected an offset";
  case NullaryError::Operation_Expected: return "Expected an operation";
  case NullaryError::Type_Count: return "Expected one type for each operand";
  case NullaryError::Result_Mismatch: return "The result type does not match the result";
  case NullaryError::Alignment_Expected: return "Expected an alignment that is a power of two";
  case NullaryError::Size_Expected: return "Expected a size below 2^24";
  case NullaryError::LineColumn_Expected: return "Expected a line or column counting from one";
  case NullaryError::Target_Misplaced: return "Only the first item may be a target";
  case NullaryError::Form_Misplaced: return "Only the first item, or the one after the target, may be a form";
  case NullaryError::Global_Expected: return "Expected global or constant";
  case NullaryError::Length_Expected: return "Expected an array length (e.g., 4)";
  case NullaryError::Constant_Expected: return "Expected a constant (e.g., 1 or @x)";
  case NullaryError::Type_TooLarge: return "The type is too large";
  case NullaryError::Field_Type_Expected: return "Expected an i or f type (e.g., i8)";
  case NullaryError::Aggregate_Expected: return "Expected an aggregate type (e.g., !pair)";
  }
  throw std::logic_error("ParserError::to_string: NullaryError out of range");
}

std::string ParserError::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Token_Expected: return fmt::format("Expected \"{}\"", arg);
  case UnaryError::Token_Invalid:
    return fmt::format("Expected target, form, define, declare, a type or a symbol, not {}", arg);
  case UnaryError::Target_Unknown: return fmt::format("Unknown target {}", arg);
  case UnaryError::Form_Unknown: return fmt::format("Unknown form {}", arg);
  case UnaryError::Length_Mismatch: return fmt::format("Expected a string of {} bytes", arg);
  case UnaryError::Type_Unknown: return fmt::format("Type !{} is not defined", arg);
  case UnaryError::Type_Redefined: return fmt::format("Type !{} is already defined", arg);
  case UnaryError::Byval_Type: return fmt::format("A byval parameter must have the type {}", arg);
  case UnaryError::Symbol_Redefined: return fmt::format("Symbol @{} is already declared or defined", arg);
  case UnaryError::Attribute_Unknown: return fmt::format("Unknown attribute \"{}\"", arg);
  case UnaryError::Attribute_Repeated: return fmt::format("Repeated attribute \"{}\"", arg);
  case UnaryError::Operation_Unknown: return fmt::format("Unknown operation {}", arg);
  case UnaryError::Suffix_Invalid: return fmt::format("Missing or wrong suffix on {}", arg);
  case UnaryError::Operand_Count: return fmt::format("Wrong number of operands for {}", arg);
  case UnaryError::Block_Redefined: return fmt::format("Block ^{} is already defined", arg);
  case UnaryError::Block_Undefined: return fmt::format("Block ^{} is never defined", arg);
  case UnaryError::Value_Undefined: return fmt::format("Value %{} is used but never defined", arg);
  case UnaryError::Class_Mismatch: return fmt::format("Value %{} is given two classes", arg);
  case UnaryError::Literal_OutOfRange: return fmt::format("Literal {} is out of range", arg);
  case UnaryError::Constant_Class: return fmt::format("Wrong class for the constant {}", arg);
  }
  throw std::logic_error("ParserError::to_string: UnaryError out of range");
}

ParserError::ParserError(NullaryError err, support::SourceLocation loc) : std::logic_error(to_string(err)), loc(loc) {}

ParserError::ParserError(UnaryError err, std::string_view arg, support::SourceLocation loc)
    : std::logic_error(to_string(err, arg)), loc(loc) {}

} // namespace pepp::tc::ssa
