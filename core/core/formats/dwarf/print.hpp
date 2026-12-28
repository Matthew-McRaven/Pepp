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
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/call_frame.hpp"
#include "core/formats/dwarf/die.hpp"
#include "core/formats/dwarf/enum_names.hpp"
#include "core/formats/dwarf/expression.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

// Format values as GNU readelf --debug-dump does.
namespace pepp::bts {

// Returns an empty string for a DWARF register number without a name.
using RegisterNameLookup = std::string_view (*)(u64 number);

// Format like %#x, which writes 0 without a 0x.
std::string alternate_form_hex(u64 value);
std::string to_string(const ExpressionOperation &operation, RegisterNameLookup register_name);
// Return the length, then each byte in hexadecimal.
std::string block_string(bits::span<const u8> block);
// Return the value with its meaning in parentheses.
std::string with_meaning(const std::string &value, const std::string &meaning);

// If decoding an operation fails, end the text with the error in angle brackets.
template <ElfEndian E>
std::string expression_string(bits::span<const u8> expression, u8 address_size, RegisterNameLookup register_name) {
  std::string ret;
  for (ByteCursor c{expression}; c.ok() && c.remaining() > 0;) {
    const auto operation = read_operation<E>(c, address_size);
    if (!ret.empty()) ret += "; ";
    ret += c.ok() ? to_string(operation, register_name) : "<" + std::string(c.error) + ">";
  }
  return ret;
}

// Return the attribute's value, followed by the meaning of an encoded one.
template <ElfEndian E>
std::string attribute_string(const DebugInfoAttribute &attribute, size_t unit_offset, u8 address_size,
                             RegisterNameLookup register_name) {
  using enum AttributeForms;
  const auto &value = attribute.value;
  if (attribute.name == AttributeNames::DW_AT_language)
    return with_meaning(std::to_string(value.number), to_string(static_cast<Languages>(value.number)));
  else if (attribute.name == AttributeNames::DW_AT_encoding)
    return with_meaning(std::to_string(value.number), to_string(static_cast<BaseTypeEncodings>(value.number)));
  switch (attribute.form) {
  case DW_FORM_string: return std::string(value.string);
  case DW_FORM_addr: [[fallthrough]];
  case DW_FORM_data4: [[fallthrough]];
  case DW_FORM_data8: [[fallthrough]];
  case DW_FORM_sec_offset: return alternate_form_hex(value.number);
  // GNU prints a .debug_info offset, but the value counts from the unit's header (Section 7.5.5).
  case DW_FORM_ref4: return "<" + alternate_form_hex(unit_offset + value.number) + ">";
  case DW_FORM_data1: [[fallthrough]];
  case DW_FORM_data2: [[fallthrough]];
  case DW_FORM_udata: [[fallthrough]];
  case DW_FORM_flag: [[fallthrough]];
  case DW_FORM_flag_present: return std::to_string(value.number);
  case DW_FORM_sdata: return std::to_string(static_cast<i64>(value.number));
  case DW_FORM_block: return block_string(value.block);
  case DW_FORM_exprloc:
    return with_meaning(block_string(value.block), expression_string<E>(value.block, address_size, register_name));
  default: return "<" + to_string(attribute.form) + ">";
  }
}

// Return the address in hexadecimal, wrapped and zero-padded to the size.
std::string address_string(u64 address, u8 address_size);
// Callers must pass the location of the current row after the instruction.
std::string call_frame_instruction_string(const CallFrameInstruction &instruction, const CommonInformationEntry &cie,
                                          u64 location, const std::string &expression,
                                          RegisterNameLookup register_name);
} // namespace pepp::bts
