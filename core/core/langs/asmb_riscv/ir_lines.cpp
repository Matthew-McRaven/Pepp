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

pepp::tc::IntegerInstruction::IntegerInstruction(std::string_view name, riscv::MnemonicDescriptor desc, u8 rd, u8 rs1,
                                                 u8 rs2, Operand imm)
    : mnemonic({name, desc}), rd(rd), rs1(rs1), rs2(rs2), imm(imm) {}

const pepp::tc::AAttribute *pepp::tc::IntegerInstruction::attribute(int type) const {
  if (type == RISCVMnemonicAttribute::TYPE) return &mnemonic;
  else return MachineIR::attribute(type);
}

int pepp::tc::IntegerInstruction::type() const { return TYPE; }

std::optional<u64> pepp::tc::IntegerInstruction::object_size(u64) const { return far ? 8 : 4; }

pepp::tc::SymbolDirective::SymbolDirective(Which which, Argument arg) : which(which), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::SymbolDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

int pepp::tc::SymbolDirective::type() const { return TYPE; }

pepp::tc::IntegerInstruction *pepp::tc::make_instruction(AsmbContext &ctx, std::string_view name,
                                                         const riscv::MnemonicDescriptor &desc,
                                                         const ParsedOperands &operands) {
  if (desc.type() == riscv::MnemonicDescriptor::Type::INVALID) return nullptr;
  Operand imm = operands.imm;
  using Dest = riscv::Operand::Destination;
  // A fence packs its predecessor and successor sets into the immediate, beside any preset bits on the descriptor.
  if (desc.sources(Dest::PRED) || desc.sources(Dest::SUCC)) {
    const u32 order = (u32(operands.pred & 0xF) << 4) | u32(operands.succ & 0xF);
    const u32 fmt = desc.get_raw_imm().value_or(0) & 0xFF;
    imm = Immediate{.value = fmt | order, .size = 2, .radix = Radix::UnsignedDecimal};
  }
  return ctx.make_line<IntegerInstruction>(name, desc, operands.rd, operands.rs1, operands.rs2, imm);
}
