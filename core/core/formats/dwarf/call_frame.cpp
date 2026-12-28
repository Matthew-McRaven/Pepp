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

#include "core/formats/dwarf/call_frame.hpp"
#include <algorithm>
#include "core/math/bitmanip/mask.hpp"

namespace {
struct OperandTableRow {
  pepp::bts::CallFrameOpcodes opcode;
  pepp::bts::detail::CallFrameOperandEncodings encodings;
};

using enum pepp::bts::CallFrameOpcodes;
using enum pepp::bts::OperandEncoding;
// Table 7.29.
constexpr OperandTableRow operand_table[] = {
    {DW_CFA_advance_loc, {}},
    {DW_CFA_offset, {{none, uleb}}},
    {DW_CFA_restore, {}},
    {DW_CFA_nop, {}},
    {DW_CFA_set_loc, {{address}}},
    {DW_CFA_advance_loc1, {{size1}}},
    {DW_CFA_advance_loc2, {{size2}}},
    {DW_CFA_advance_loc4, {{size4}}},
    {DW_CFA_offset_extended, {{uleb, uleb}}},
    {DW_CFA_restore_extended, {{uleb}}},
    {DW_CFA_undefined, {{uleb}}},
    {DW_CFA_same_value, {{uleb}}},
    {DW_CFA_register, {{uleb, uleb}}},
    {DW_CFA_remember_state, {}},
    {DW_CFA_restore_state, {}},
    {DW_CFA_def_cfa, {{uleb, uleb}}},
    {DW_CFA_def_cfa_register, {{uleb}}},
    {DW_CFA_def_cfa_offset, {{uleb}}},
    {DW_CFA_def_cfa_expression, {.has_expression = true}},
    {DW_CFA_expression, {.operands = {uleb}, .has_expression = true}},
    {DW_CFA_offset_extended_sf, {{uleb, sleb}}},
    {DW_CFA_def_cfa_sf, {{uleb, sleb}}},
    {DW_CFA_def_cfa_offset_sf, {{sleb}}},
    {DW_CFA_val_offset, {{uleb, uleb}}},
    {DW_CFA_val_offset_sf, {{uleb, sleb}}},
    {DW_CFA_val_expression, {.operands = {uleb}, .has_expression = true}},
};
} // namespace

std::optional<pepp::bts::detail::CallFrameOperandEncodings>
pepp::bts::detail::operand_encodings(CallFrameOpcodes opcode) {
  const auto row = std::ranges::find(operand_table, opcode, &OperandTableRow::opcode);
  if (row == std::ranges::end(operand_table)) return std::nullopt;
  return row->encodings;
}

pepp::bts::CallFrameOpcodes pepp::bts::detail::advance_loc_opcode(u64 delta) {
  if (delta <= primary_operand_mask) return DW_CFA_advance_loc;
  else if (delta <= bits::mask(1)) return DW_CFA_advance_loc1;
  else if (delta <= bits::mask(2)) return DW_CFA_advance_loc2;
  else if (delta <= bits::mask(4)) return DW_CFA_advance_loc4;
  throw std::logic_error("advance_loc_opcode: delta exceeds 32 bits");
}

u64 pepp::bts::next_location(const CallFrameInstruction &instruction, const CommonInformationEntry &cie, u64 location) {
  switch (instruction.opcode) {
  case DW_CFA_set_loc: return instruction.operands[0];
  case DW_CFA_advance_loc: [[fallthrough]];
  case DW_CFA_advance_loc1: [[fallthrough]];
  case DW_CFA_advance_loc2: [[fallthrough]];
  case DW_CFA_advance_loc4: return location + instruction.operands[0] * cie.code_alignment_factor;
  default: return location;
  }
}
