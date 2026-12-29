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

#include <type_traits>
#include "core/arch/riscv/asmb/rv_mnemonics.hpp"
#include "core/compile/ir_machine/line_base.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/instruction.hpp"
#include "core/langs/asmb_riscv/ir_attributes.hpp"

namespace pepp::tc::asmb_riscv {
enum class IRType : int { Instruction = static_cast<int>(MachineIR::Type::FirstUser) };

struct IntegerInstruction : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Instruction);
  IntegerInstruction(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd = 0, u8 rs1 = 0, u8 rs2 = 0,
                     asmb::Operand imm = {});
  const AAttribute *attribute(int type) const override;
  int type() const override;
  std::optional<u64> object_code_size(u64 base_address) const override;

  MnemonicAttribute mnemonic;
  u8 rd = 0, rs1 = 0, rs2 = 0;
  asmb::Operand imm;
  // assign_addresses sets far on a conditional branch whose target is undefined, in another section or out of range.
  bool far = false;
};

// Values of fields as parsed for an instruction. Some duplication w.r.t. riscv::Values, but this representation
// provides stronger typing for immediates.
struct ParsedOperands {
  u8 rd = 0, rs1 = 0, rs2 = 0;
  // Only used by fence instructions to avoid having to read-modify-write immediate.
  u8 pred = 0, succ = 0;
  asmb::Operand imm;
};

// Returns nullptr if the descriptor is invalid.
IntegerInstruction *make_instruction(asmb::Context &ctx, std::string_view name, const riscv::MnemonicDescriptor &desc,
                                     const ParsedOperands &operands);

struct SymbolDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::SymbolDirective);
  enum class Which { Global, Local, Weak, Hidden } which;
  // Arg must always be an identifier
  SymbolDirective(Which which, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

static_assert(std::is_trivially_destructible_v<IntegerInstruction>);
static_assert(std::is_trivially_destructible_v<SymbolDirective>);
} // namespace pepp::tc::asmb_riscv
