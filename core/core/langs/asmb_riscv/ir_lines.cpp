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

#include "core/langs/asmb_riscv/ir_lines.hpp"
#include <stdexcept>

pepp::tc::asmb_riscv::IntegerInstruction::IntegerInstruction(std::string_view name, riscv::MnemonicDescriptor desc,
                                                             u8 rd, u8 rs1, u8 rs2, asmb::Operand imm)
    : mnemonic({name, desc}), rd(rd), rs1(rs1), rs2(rs2), imm(imm) {}

pepp::tc::asmb_riscv::IntegerInstruction::IntegerInstruction(const Instruction &instruction)
    : IntegerInstruction(riscv::find_mnemonic(instruction.op).name, riscv::find_mnemonic(instruction.op).mn,
                         instruction.rd, instruction.rs1, instruction.rs2, instruction.imm) {}

const pepp::tc::AAttribute *pepp::tc::asmb_riscv::IntegerInstruction::attribute(int type) const {
  if (type == MnemonicAttribute::TYPE) return &mnemonic;
  else return MachineIR::attribute(type);
}

int pepp::tc::asmb_riscv::IntegerInstruction::type() const { return TYPE; }

std::optional<u64> pepp::tc::asmb_riscv::IntegerInstruction::object_code_size(u64) const { return far ? 8 : 4; }

pepp::tc::asmb_riscv::SymbolDirective::SymbolDirective(Which which, Argument arg) : which(which), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::asmb_riscv::SymbolDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

int pepp::tc::asmb_riscv::SymbolDirective::type() const { return TYPE; }

pepp::tc::asmb_riscv::OptionDirective::OptionDirective(std::string_view option) : option(option) {}

int pepp::tc::asmb_riscv::OptionDirective::type() const { return TYPE; }

pepp::tc::asmb_riscv::AttributeDirective::AttributeDirective(std::string_view name, u64 tag, asmb::Operand value)
    : name(name), tag(tag), value(value) {}

int pepp::tc::asmb_riscv::AttributeDirective::type() const { return TYPE; }

pepp::tc::asmb_riscv::IdentDirective::IdentDirective(asmb::String text) : text(text) {}

int pepp::tc::asmb_riscv::IdentDirective::type() const { return TYPE; }

pepp::tc::asmb_riscv::CommonDirective::CommonDirective(core::symbol::Entry *symbol, u32 size, u32 alignment)
    : symbol(symbol), size(size), alignment(alignment) {}

int pepp::tc::asmb_riscv::CommonDirective::type() const { return TYPE; }

pepp::tc::asmb_riscv::IntegerInstruction *pepp::tc::asmb_riscv::make_instruction(asmb::Context &ctx,
                                                                                 std::string_view name,
                                                                                 const riscv::MnemonicDescriptor &desc,
                                                                                 const ParsedOperands &operands) {
  if (desc.type() == riscv::MnemonicDescriptor::Type::INVALID)
    throw std::logic_error("make_instruction: the descriptor is invalid");
  asmb::Operand imm = operands.imm;
  using Dest = riscv::Operand::Destination;
  // A fence packs its predecessor and successor sets into the immediate, beside any preset bits on the descriptor.
  if (desc.sources(Dest::PRED) || desc.sources(Dest::SUCC)) {
    const u32 order = (u32(operands.pred & 0xF) << 4) | u32(operands.succ & 0xF);
    const u32 fmt = desc.get_raw_imm().value_or(0) & 0xFF;
    imm = asmb::Immediate{.value = fmt | order, .size = 2, .format = asmb::LiteralFormat::UnsignedDecimal};
  }
  return ctx.make_line<IntegerInstruction>(name, desc, operands.rd, operands.rs1, operands.rs2, imm);
}
