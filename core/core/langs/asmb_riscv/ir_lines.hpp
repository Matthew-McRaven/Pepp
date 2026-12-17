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
#include "core/compile/ir_linear/line_base.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/instruction.hpp"
#include "core/langs/asmb_riscv/ir_attributes.hpp"

namespace pepp::tc {
enum class RISCVDotCommands : int {
  ASCIZ = static_cast<int>(DotCommands::FIRST_USER),
  ALIGN_P2,
  ALIGN_BYTE,
  SYMBOL_GLOBAL,
  SYMBOL_LOCAL,
  SYMBOL_WEAK,
  SYMBOL_HIDDEN,
  SECTION_TEXT,
  SECTION_BSS,
  SECTION_RODATA,
  SECTION_DATA,
  USER_ERROR,
};
enum class RISCVIRType : int { R = static_cast<int>(LinearIRType::FirstUser), I, S, B, U, J };
struct IntegerInstruction : public LinearIR {
  IntegerInstruction(std::string_view name, riscv::MnemonicDescriptor desc);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;

  RISCVMnemonicAttribute mnemonic;
  u8 rd, rs1, rs2;
  Operand imm;
};

struct RTypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::R);
  RTypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd, u8 rs1, u8 rs2);
  int type() const override;
};

struct ITypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::I);
  ITypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd, u8 rs1, Operand imm);
  int type() const override;
};

struct STypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::S);
  STypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rs1, u8 rs2, Operand imm);
  int type() const override;
};

struct BTypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::B);
  BTypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rs1, u8 rs2, Operand imm);
  int type() const override;
  std::optional<u64> object_size(u64 base_address) const override;
  // Set by riscv_assign_addresses when the distance to the target is unknown until link time. A far branch is encoded
  // as the inverted branch over a jal to the target.
  bool far = false;
};

struct UTypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::U);
  UTypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd, Operand imm);
  int type() const override;
};

struct JTypeIR : public IntegerInstruction {
  static constexpr int TYPE = static_cast<int>(RISCVIRType::J);
  JTypeIR(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd, Operand imm);
  int type() const override;
};

// Values of fields as parsed for an instruction. Some duplication w.r.t. riscv::Values, but this representation
// provides stronger typing for immediates.
struct ParsedOperands {
  u8 rd = 0, rs1 = 0, rs2 = 0;
  // Only used by fence instructions to avoid having to read-modify-write immediate.
  u8 pred = 0, succ = 0;
  Operand imm;
};

// Select the correct subclass based on MnemonicDescriptor.
IntegerInstruction *make_instruction(AsmbContext &ctx, std::string_view name, const riscv::MnemonicDescriptor &desc,
                                     const ParsedOperands &operands);

struct DotSymbol : public LinearIR {
  static constexpr int TYPE = static_cast<int>(LinearIRType::DotSymbol);
  enum class Which { Global, Local, Weak, Hidden } which;
  // Arg must always be an identifier
  DotSymbol(Which which, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

static_assert(std::is_trivially_destructible_v<IntegerInstruction>);
static_assert(std::is_trivially_destructible_v<RTypeIR>);
static_assert(std::is_trivially_destructible_v<ITypeIR>);
static_assert(std::is_trivially_destructible_v<STypeIR>);
static_assert(std::is_trivially_destructible_v<BTypeIR>);
static_assert(std::is_trivially_destructible_v<UTypeIR>);
static_assert(std::is_trivially_destructible_v<JTypeIR>);
static_assert(std::is_trivially_destructible_v<DotSymbol>);
} // namespace pepp::tc
