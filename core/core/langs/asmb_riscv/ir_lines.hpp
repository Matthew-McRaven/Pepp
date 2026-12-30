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
enum class IRType : int {
  Instruction = static_cast<int>(MachineIR::Type::FirstUser),
  Option,
  Attribute,
  Ident,
  Common
};

struct IntegerInstruction;

// One RV32I instruction for asmb::Streamer.
struct Instruction {
  using Line = IntegerInstruction;
  RvOp op = RvOp::INVALID;
  u8 rd = 0, rs1 = 0, rs2 = 0;
  asmb::Operand imm;
};

struct IntegerInstruction : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Instruction);
  IntegerInstruction(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd = 0, u8 rs1 = 0, u8 rs2 = 0,
                     asmb::Operand imm = {});
  explicit IntegerInstruction(const Instruction &instruction);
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
  // Function, Object and NoType are the arguments of .type.
  enum class Which { Global, Local, Weak, Hidden, Function, Object, NoType } which;
  // Arg must always be an identifier
  SymbolDirective(Which which, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

struct OptionDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Option);
  // The text must outlive the line.
  explicit OptionDirective(std::string_view option);
  int type() const override;
  std::string_view option;
};

struct AttributeDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Attribute);
  // The name must outlive the line. An odd tag needs a string, and an even one an immediate.
  AttributeDirective(std::string_view name, u64 tag, asmb::Operand value);
  int type() const override;
  // The name as written, or the tag in decimal.
  std::string_view name;
  u64 tag;
  asmb::Operand value;
};

// A string placed in the .comment section.
struct IdentDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Ident);
  explicit IdentDirective(asmb::String text);
  int type() const override;
  asmb::String text;
};

// The definition of a common symbol (e.g., `.comm x, 4, 4`). After a .local, it allocates the symbol in .bss.
struct CommonDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Common);
  CommonDirective(core::symbol::Entry *symbol, u32 size, u32 alignment);
  int type() const override;
  core::symbol::Entry *symbol;
  // In bytes.
  u32 size, alignment;
};

static_assert(std::is_trivially_destructible_v<IntegerInstruction>);
static_assert(std::is_trivially_destructible_v<SymbolDirective>);
static_assert(std::is_trivially_destructible_v<OptionDirective>);
static_assert(std::is_trivially_destructible_v<AttributeDirective>);
static_assert(std::is_trivially_destructible_v<IdentDirective>);
static_assert(std::is_trivially_destructible_v<CommonDirective>);
} // namespace pepp::tc::asmb_riscv
