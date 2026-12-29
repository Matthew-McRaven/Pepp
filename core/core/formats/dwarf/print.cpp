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

#include "core/formats/dwarf/print.hpp"
#include <fmt/format.h>
#include <iterator>
#include <optional>
#include "core/math/bitmanip/mask.hpp"

std::string pepp::bts::alternate_form_hex(u64 value) { return value == 0 ? "0" : fmt::format("{:#x}", value); }

namespace {
std::string operand_string(pepp::bts::OperandEncoding encoding, u64 operand) {
  using enum pepp::bts::OperandEncoding;
  switch (encoding) {
  case none: return "";
  case address: return fmt::format("{:x}", operand);
  case signed_size1: [[fallthrough]];
  case signed_size2: [[fallthrough]];
  case signed_size4: [[fallthrough]];
  case signed_size8: [[fallthrough]];
  case sleb: return fmt::format("{}", static_cast<i64>(operand));
  default: return fmt::format("{}", operand);
  }
}

// Returns the register number of DW_OP_reg<n> and DW_OP_breg<n>, or nullopt (Sections 2.6.1.1.3 and 2.5.1.2).
std::optional<u64> register_in_opcode(pepp::bts::Operations op) {
  using enum pepp::bts::Operations;
  if (op >= DW_OP_reg0 && op <= DW_OP_reg31) return bits::to_underlying(op) - bits::to_underlying(DW_OP_reg0);
  else if (op >= DW_OP_breg0 && op <= DW_OP_breg31) return bits::to_underlying(op) - bits::to_underlying(DW_OP_breg0);
  else return std::nullopt;
}
} // namespace

std::string pepp::bts::to_string(const ExpressionOperation &operation, RegisterNameLookup register_name) {
  const auto &[op, encodings, operands] = operation;
  const auto append_register = [&](std::string &text, u64 number) {
    const auto name = register_name(number);
    text += name.empty() ? fmt::format(" (r{})", number) : fmt::format(" ({})", name);
  };
  auto ret = to_string(op);
  if (const auto number = register_in_opcode(op)) append_register(ret, *number);
  if (encodings[0] != OperandEncoding::none) ret += ": " + operand_string(encodings[0], operands[0]);
  if (op == Operations::DW_OP_regx || op == Operations::DW_OP_bregx) append_register(ret, operands[0]);
  if (encodings[1] != OperandEncoding::none) ret += " " + operand_string(encodings[1], operands[1]);
  return ret;
}

std::string pepp::bts::with_meaning(const std::string &value, const std::string &meaning) {
  return value + "\t(" + meaning + ")";
}

std::string pepp::bts::block_string(bits::span<const u8> block) {
  auto ret = fmt::format("{} byte block: ", block.size());
  for (const u8 byte : block) fmt::format_to(std::back_inserter(ret), "{:x} ", byte);
  return ret;
}

std::string pepp::bts::address_string(u64 address, u8 address_size) {
  return fmt::format("{:0{}x}", address & bits::mask(address_size), 2 * address_size);
}

std::string pepp::bts::call_frame_instruction_string(const CallFrameInstruction &instruction,
                                                     const CommonInformationEntry &cie, u64 location,
                                                     const std::string &expression, RegisterNameLookup register_name) {
  using enum CallFrameOpcodes;
  const auto &[opcode, operands, block] = instruction;
  const auto name = to_string(opcode);
  const auto register_string = [&](u64 number) {
    const auto register_text = register_name(number);
    return register_text.empty() ? fmt::format("r{}", number) : fmt::format("r{} ({})", number, register_text);
  };
  // Section 6.4.1 factors the offsets of a CIE and its FDEs. The signed product of a malformed factor can overflow.
  const auto offset = [&](u64 factored) {
    return static_cast<i64>(factored * static_cast<u64>(cie.data_alignment_factor));
  };
  switch (opcode) {
  case DW_CFA_set_loc: return fmt::format("{}: {}", name, address_string(location, cie.address_size));
  case DW_CFA_advance_loc: [[fallthrough]];
  case DW_CFA_advance_loc1: [[fallthrough]];
  case DW_CFA_advance_loc2: [[fallthrough]];
  case DW_CFA_advance_loc4:
    return fmt::format("{}: {} to {}", name, operands[0] * cie.code_alignment_factor,
                       address_string(location, cie.address_size));
  case DW_CFA_offset: [[fallthrough]];
  case DW_CFA_offset_extended: [[fallthrough]];
  case DW_CFA_offset_extended_sf:
    return fmt::format("{}: {} at cfa{:+}", name, register_string(operands[0]), offset(operands[1]));
  case DW_CFA_val_offset: [[fallthrough]];
  case DW_CFA_val_offset_sf:
    return fmt::format("{}: {} is cfa{:+}", name, register_string(operands[0]), offset(operands[1]));
  case DW_CFA_restore: [[fallthrough]];
  case DW_CFA_restore_extended: [[fallthrough]];
  case DW_CFA_undefined: [[fallthrough]];
  case DW_CFA_same_value: [[fallthrough]];
  case DW_CFA_def_cfa_register: return fmt::format("{}: {}", name, register_string(operands[0]));
  case DW_CFA_register:
    return fmt::format("{}: {} in {}", name, register_string(operands[0]), register_string(operands[1]));
  case DW_CFA_def_cfa: return fmt::format("{}: {} ofs {}", name, register_string(operands[0]), operands[1]);
  case DW_CFA_def_cfa_sf: return fmt::format("{}: {} ofs {}", name, register_string(operands[0]), offset(operands[1]));
  case DW_CFA_def_cfa_offset: return fmt::format("{}: {}", name, operands[0]);
  case DW_CFA_def_cfa_offset_sf: return fmt::format("{}: {}", name, offset(operands[0]));
  case DW_CFA_def_cfa_expression: return fmt::format("{} ({})", name, expression);
  case DW_CFA_expression: [[fallthrough]];
  case DW_CFA_val_expression: return fmt::format("{}: {} ({})", name, register_string(operands[0]), expression);
  default: return name;
  }
}
