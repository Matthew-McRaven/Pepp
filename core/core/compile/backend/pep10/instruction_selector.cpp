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

#include "core/compile/backend/pep10/instruction_selector.hpp"
#include <fmt/format.h>
#include <stdexcept>
#include <string_view>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
constexpr const auto &ADDSP = *pep::row_of(pep::pep10::instructions, "ADDSP");
constexpr const auto &LDWA = *pep::row_of(pep::pep10::instructions, "LDWA");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &SUBSP = *pep::row_of(pep::pep10::instructions, "SUBSP");

constexpr u8 word_bytes = 2;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("InstructionSelector: {} is not supported", what));
}
} // namespace

void define_function_symbols(AsmbContext &ctx, const ssa::Module &module) {
  for (const auto &fn : module.functions) ctx.symbol_table()->define(module.names.text(fn->name));
}

InstructionSelector::InstructionSelector(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                                         Streamer<PepInstruction> &streamer)
    : _fn(fn), _module(module), _frame(frame), _streamer(streamer) {}

void InstructionSelector::select_function() {
  const auto result = ssa::promoted_class(_fn.signature.result.type, _module.layout);
  if (_fn.signature.result.aggregate || (result && ssa::size_of(*result) > word_bytes))
    unsupported("an aggregate or wide result");

  const auto name = _module.names.text(_fn.name);
  core::symbol::Entry *symbol = _streamer.context().symbol_table()->get(name).value().get();
  if (_fn.linkage != ssa::Linkage::Internal) {
    symbol->binding = core::symbol::Binding::Global;
    const SymbolReference reference{.target = {.symbol = symbol}, .size = word_bytes};
    _streamer.allocate_line<DotAnnotate>(DotAnnotate::Which::EXPORT, Argument{reference});
  }
  _streamer.append_label(symbol);

  if (_frame.size != 0) place(SUBSP, pep::AddrMode::I, Immediate{.value = _frame.size, .size = word_bytes});
  for (const ssa::Block *block : _fn.blocks) {
    for (const ssa::Ins &ins : block->ins) select(ins);
    select(block->jump);
  }
}

void InstructionSelector::select(const ssa::Ins &ins) {
  // The frame layout already reserves an Alloc's memory.
  if (ins.op.op != ssa::Op::Alloc && ins.op.op != ssa::Op::Nop)
    unsupported(fmt::format("the operation {}", ssa::op_info(ins.op.op).name));
}

void InstructionSelector::select(const ssa::Jump &jump) {
  if (jump.op != ssa::JumpOp::Ret) unsupported(fmt::format("the jump {}", ssa::jump_info(jump.op).name));
  else if (jump.arg) {
    const auto value = ssa::integer_constant(_fn, jump.arg);
    if (!value) unsupported("a returned value other than an integer constant");
    const u64 result_bits = bits::sign_extend(static_cast<u64>(*value), word_bytes);
    place(LDWA, pep::AddrMode::I, Immediate{.value = result_bits, .size = word_bytes, .radix = Radix::SignedDecimal});
  }
  if (_frame.size != 0) place(ADDSP, pep::AddrMode::I, Immediate{.value = _frame.size, .size = word_bytes});
  place(RET);
}

void InstructionSelector::place(const pep::InstructionDefinition &row, pep::AddrMode mode, Operand operand) {
  _streamer.append_instruction(PepInstruction{.row = &row, .mode = mode, .operand = operand});
}

} // namespace pepp::tc::backend::pep10
