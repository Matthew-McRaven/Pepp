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
#include "core/langs/tac/parser_error.hpp"
#include <stdexcept>
#include "fmt/format.h"

namespace pepp::tc::tac {

std::string to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Name_Expected: return "expected a name";
  case NullaryError::Symbol_Expected: return "expected a symbol (e.g., @main)";
  case NullaryError::Value_Expected: return "expected a temporary (e.g., %x)";
  case NullaryError::Block_Expected: return "expected a block (e.g., ^start)";
  case NullaryError::Operand_Expected: return "expected an operand";
  case NullaryError::Terminator_Expected: return "expected a terminator";
  case NullaryError::Type_Expected: return "expected a data type (e.g., s8)";
  case NullaryError::Class_Expected: return "expected a value class (e.g., i16)";
  case NullaryError::String_Expected: return "expected a string";
  case NullaryError::Offset_Expected: return "expected an offset";
  case NullaryError::Operation_Expected: return "expected an operation";
  case NullaryError::Type_Count: return "expected one type for each operand";
  case NullaryError::Result_Mismatch: return "the result type does not match the result";
  case NullaryError::Alignment_Expected: return "expected an alignment that is a power of two";
  case NullaryError::Size_Expected: return "expected a size below 2^22";
  case NullaryError::LineColumn_Expected: return "expected a line or column counting from one";
  case NullaryError::Target_Misplaced: return "only the first item may be a target";
  case NullaryError::Form_Misplaced: return "only the first item, or the one after the target, may be a form";
  case NullaryError::Global_Expected: return "expected global or constant";
  case NullaryError::Length_Expected: return "expected an array length (e.g., 4)";
  case NullaryError::Constant_Expected: return "expected a constant (e.g., 1 or @x)";
  case NullaryError::Type_TooLarge: return "the type is too large";
  case NullaryError::FieldType_Expected: return "expected a signless integer type or a floating-point type (e.g., i8)";
  case NullaryError::Aggregate_Expected: return "expected an aggregate type (e.g., !pair)";
  case NullaryError::SlotBytes_Expected: return "expected the size or offset of a stack slot (e.g., 4)";
  }
  throw std::logic_error("to_string: NullaryError out of range");
}

std::string to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Token_Expected: return fmt::format("expected \"{}\"", arg);
  case UnaryError::Token_Invalid:
    return fmt::format("expected target, form, define, declare, a type or a symbol, not {}", arg);
  case UnaryError::Target_Unknown: return fmt::format("unknown target {}", arg);
  case UnaryError::Form_Unknown: return fmt::format("unknown form {}", arg);
  case UnaryError::Length_Mismatch: return fmt::format("expected a string of {} bytes", arg);
  case UnaryError::Type_Unknown: return fmt::format("type !{} is not defined", arg);
  case UnaryError::Type_Redefined: return fmt::format("redefinition of type !{}", arg);
  case UnaryError::Attribute_Unknown: return fmt::format("unknown attribute \"{}\"", arg);
  case UnaryError::Attribute_Duplicate: return fmt::format("repeated attribute \"{}\"", arg);
  case UnaryError::Operation_Unknown: return fmt::format("unknown operation {}", arg);
  case UnaryError::Suffix_Invalid: return fmt::format("missing or wrong suffix on {}", arg);
  case UnaryError::Block_Redefined: return fmt::format("redefinition of block ^{}", arg);
  case UnaryError::Block_Undefined: return fmt::format("block ^{} is never defined", arg);
  case UnaryError::DollarId_Unknown: return fmt::format("unknown register or stack slot ${}", arg);
  case UnaryError::Literal_OutOfRange: return fmt::format("literal {} is out of range", arg);
  case UnaryError::Operand_Class: return fmt::format("wrong class for the operand {}", arg);
  }
  throw std::logic_error("to_string: UnaryError out of range");
}

std::string to_string(const ParserErrorCode &code, std::string_view arg) {
  if (const auto *nullary = std::get_if<NullaryError>(&code)) return to_string(*nullary);
  else if (const auto *unary = std::get_if<UnaryError>(&code)) return to_string(*unary, arg);
  return to_string(std::get<VerifierErrorCode>(code), arg);
}

} // namespace pepp::tc::tac
