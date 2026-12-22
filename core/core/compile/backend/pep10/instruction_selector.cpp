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
#include <algorithm>
#include <fmt/format.h>
#include <stdexcept>
#include <string_view>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
constexpr const auto &ADDSP = *pep::row_of(pep::pep10::instructions, "ADDSP");
constexpr const auto &LDWA = *pep::row_of(pep::pep10::instructions, "LDWA");
constexpr const auto &LDWX = *pep::row_of(pep::pep10::instructions, "LDWX");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &STWA = *pep::row_of(pep::pep10::instructions, "STWA");
constexpr const auto &STWX = *pep::row_of(pep::pep10::instructions, "STWX");
constexpr const auto &SUBSP = *pep::row_of(pep::pep10::instructions, "SUBSP");

constexpr u8 word_bytes = 2;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("InstructionSelector: {} is not supported", what));
}

const pep::InstructionDefinition &load_row(ralloc::RegisterID reg) { return reg == register_a ? LDWA : LDWX; }
const pep::InstructionDefinition &store_row(ralloc::RegisterID reg) { return reg == register_a ? STWA : STWX; }

Immediate word_immediate(u64 value, Radix radix = Radix::UnsignedDecimal) {
  return {.value = value, .size = word_bytes, .radix = radix};
}

// Returns an immediate location for the low 16 bits of the integer.
ValueLocation immediate_location(i64 integer) {
  // Immediate::value takes a sign-extended bit pattern.
  const u64 result_bits = bits::sign_extend(static_cast<u64>(integer), word_bytes);
  return {{}, pep::AddrMode::I, word_immediate(result_bits, Radix::SignedDecimal)};
}
} // namespace

void define_function_symbols(AsmbContext &ctx, const ssa::Module &module) {
  for (const auto &fn : module.functions) ctx.symbol_table()->define(module.names.text(fn->name));
}

InstructionSelector::InstructionSelector(const FunctionLoweringInfo &info, Streamer<PepInstruction> &streamer)
    : _info(info), _streamer(streamer) {}

void InstructionSelector::select_function() {
  const ssa::Function &fn = _info.fn;
  const auto result = ssa::promoted_class(fn.signature.result.type, _info.module.layout);
  if (fn.signature.result.aggregate || (result && ssa::size_of(*result) > word_bytes))
    unsupported("an aggregate or wide result");

  const auto name = _info.module.names.text(fn.name);
  core::symbol::Entry *symbol = _streamer.context().symbol_table()->get(name).value().get();
  if (fn.linkage != ssa::Linkage::Internal) {
    symbol->binding = core::symbol::Binding::Global;
    const SymbolReference reference{.target = {.symbol = symbol}, .size = word_bytes};
    _streamer.allocate_line<DotAnnotate>(DotAnnotate::Which::EXPORT, Argument{reference});
  }
  _streamer.append_label(symbol);

  place_prologue();
  for (const ssa::Block *block : fn.blocks)
    for (u32 i = 0; i <= block->ins.size(); ++i) select(ssa::InsSite{block, i});
}

u32 InstructionSelector::size_in_bytes(ssa::InsSite site) {
  const AsmbContext &ctx = _streamer.context();
  StreamerBase::Checkpoint trial(_streamer);
  const std::size_t first = ctx.lines().size();
  select(site);
  u32 ret = 0;
  // Each selected line is an instruction, so it has a size.
  for (const MachineIR *line : ctx.lines().subspan(first)) ret += static_cast<u32>(line->object_size(0).value());
  trial.rollback();
  return ret;
}

void InstructionSelector::place_prologue() {
  if (_info.frame.size != 0) place(SUBSP, pep::AddrMode::I, word_immediate(_info.frame.size));
  const ArgumentLocations locations = locate_arguments(_info.fn.signature, _info.module);
  // Move the parameters in order, since loading a later one may overwrite A, where the first argument arrives.
  for (std::size_t i = 0; i < locations.arguments.size(); ++i) {
    const ssa::TmpID param = _info.fn.start()->params.at(i);
    // A byval parameter needs no move, since we recompute its address at each use.
    if (_info.base_offsets.find(param)) continue;
    // A parameter that nothing reads has no register, and has a label only if its argument is on the stack.
    const ralloc::RegisterID argument_reg = locations.arguments[i].reg,
                             param_reg = _info.assignment.registers[param.value];
    if (argument_reg && param_reg) copy_register(argument_reg, param_reg);
    else if (argument_reg && _info.labels[param.value])
      place(store_row(argument_reg), pep::AddrMode::S, slot_location(param).operand);
    // A stack argument is already in its slot, so only a parameter with a register needs a load.
    else if (param_reg) place(load_row(param_reg), pep::AddrMode::S, slot_location(param).operand);
  }
}

void InstructionSelector::select(ssa::InsSite site) {
  if (site.index == site.block->ins.size()) return select(site.block->jump);
  const ssa::Ins &ins = site.block->ins[site.index];
  // The frame layout already reserves an Alloc's memory.
  if (ins.op.op == ssa::Op::Alloc || ins.op.op == ssa::Op::Nop) return;
  else if (ins.op.op != ssa::Op::Copy) unsupported(fmt::format("the operation {}", ssa::op_info(ins.op.op).name));
  else if (ins.cls != ssa::ValueClass::I16) unsupported("a copy of a class other than i16");

  const ssa::TmpID to = ins.to.tmp_id();
  // Place nothing for a known value, since we recompute it at each use.
  if (_info.base_offsets.find(to)) return;
  else if (const ralloc::RegisterID reg = _info.assignment.registers[to.value]) load(ins.args[0], reg);
  // Omit the copy if its result has neither a register nor a label, since nothing reads it.
  else if (_info.labels[to.value]) store(ins.args[0], to, site);
}

void InstructionSelector::select(const ssa::Jump &jump) {
  if (jump.op != ssa::JumpOp::Ret) unsupported(fmt::format("the jump {}", ssa::jump_info(jump.op).name));
  else if (jump.arg) load(jump.arg, register_a);
  if (_info.frame.size != 0) place(ADDSP, pep::AddrMode::I, word_immediate(_info.frame.size));
  place(RET);
}

ValueLocation InstructionSelector::location_of(ssa::Ref ref) const {
  if (const auto integer = ssa::integer_constant(_info.fn, ref)) return immediate_location(*integer);
  else if (!ref.is_tmp()) unsupported("a constant other than an integer");

  const ssa::TmpID tmp = ref.tmp_id();
  if (const ssa::BaseOffset *base_offset = _info.base_offsets.find(tmp)) {
    if (base_offset->has_base()) unsupported("an address");
    return immediate_location(base_offset->offset);
  } else if (const ralloc::RegisterID reg = _info.assignment.registers[tmp.value]) return {reg};
  else if (_info.labels[tmp.value]) return slot_location(tmp);
  else unsupported("a temporary with neither a register nor a slot label");
}

ValueLocation InstructionSelector::slot_location(ssa::TmpID tmp) const {
  const SymbolReference reference{.target = {.symbol = _info.labels[tmp.value], .addend = _pushed}, .size = word_bytes};
  return {{}, pep::AddrMode::S, reference};
}

ralloc::RegisterID InstructionSelector::free_register(ssa::InsSite site) const {
  const std::span<const ssa::TmpID> live = _info.liveness.live_after(site);
  for (const ralloc::RegisterID reg : {register_a, register_x}) {
    const auto holds = [&](ssa::TmpID tmp) { return _info.assignment.registers[tmp.value] == reg; };
    if (std::ranges::none_of(live, holds)) return reg;
  }
  return {};
}

void InstructionSelector::load(ssa::Ref ref, ralloc::RegisterID reg) {
  if (ref == ssa::undef) return;
  const ValueLocation from = location_of(ref);
  if (from.reg) copy_register(from.reg, reg);
  else place(load_row(reg), from.mode, from.operand);
}

void InstructionSelector::store(ssa::Ref ref, ssa::TmpID to, ssa::InsSite site) {
  if (ref == ssa::undef || ref == ssa::Ref::tmp(to)) return;
  const ValueLocation from = location_of(ref);
  if (from.reg) place(store_row(from.reg), pep::AddrMode::S, slot_location(to).operand);
  else {
    // Pep/10 stores only from a register, so load the value into one that is free. If neither is, save A and restore it
    // after the store.
    const ralloc::RegisterID free_reg = free_register(site), scratch = free_reg ? free_reg : register_a;
    if (!free_reg) push(scratch);
    load(ref, scratch);
    place(store_row(scratch), pep::AddrMode::S, slot_location(to).operand);
    if (!free_reg) pop(scratch);
  }
}

// Copy through the stack, since no Pep/10 instruction moves one register to the other.
void InstructionSelector::copy_register(ralloc::RegisterID from, ralloc::RegisterID to) {
  if (from == to) return;
  push(from);
  pop(to);
}

void InstructionSelector::push(ralloc::RegisterID reg) {
  place(SUBSP, pep::AddrMode::I, word_immediate(word_bytes));
  _pushed += word_bytes;
  place(store_row(reg), pep::AddrMode::S, word_immediate(0));
}

void InstructionSelector::pop(ralloc::RegisterID reg) {
  place(load_row(reg), pep::AddrMode::S, word_immediate(0));
  place(ADDSP, pep::AddrMode::I, word_immediate(word_bytes));
  _pushed -= word_bytes;
}

void InstructionSelector::place(const pep::InstructionDefinition &row, pep::AddrMode mode, Operand operand) {
  _streamer.append_instruction(PepInstruction{.row = &row, .mode = mode, .operand = operand});
}

} // namespace pepp::tc::backend::pep10
