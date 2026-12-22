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
#include <utility>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
constexpr const auto &ADDA = *pep::row_of(pep::pep10::instructions, "ADDA");
constexpr const auto &ADDSP = *pep::row_of(pep::pep10::instructions, "ADDSP");
constexpr const auto &ADDX = *pep::row_of(pep::pep10::instructions, "ADDX");
constexpr const auto &ANDA = *pep::row_of(pep::pep10::instructions, "ANDA");
constexpr const auto &ANDX = *pep::row_of(pep::pep10::instructions, "ANDX");
constexpr const auto &LDWA = *pep::row_of(pep::pep10::instructions, "LDWA");
constexpr const auto &LDWX = *pep::row_of(pep::pep10::instructions, "LDWX");
constexpr const auto &NEGA = *pep::row_of(pep::pep10::instructions, "NEGA");
constexpr const auto &NEGX = *pep::row_of(pep::pep10::instructions, "NEGX");
constexpr const auto &NOTA = *pep::row_of(pep::pep10::instructions, "NOTA");
constexpr const auto &NOTX = *pep::row_of(pep::pep10::instructions, "NOTX");
constexpr const auto &ORA = *pep::row_of(pep::pep10::instructions, "ORA");
constexpr const auto &ORX = *pep::row_of(pep::pep10::instructions, "ORX");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &STWA = *pep::row_of(pep::pep10::instructions, "STWA");
constexpr const auto &STWX = *pep::row_of(pep::pep10::instructions, "STWX");
constexpr const auto &SUBA = *pep::row_of(pep::pep10::instructions, "SUBA");
constexpr const auto &SUBSP = *pep::row_of(pep::pep10::instructions, "SUBSP");
constexpr const auto &SUBX = *pep::row_of(pep::pep10::instructions, "SUBX");
constexpr const auto &XORA = *pep::row_of(pep::pep10::instructions, "XORA");
constexpr const auto &XORX = *pep::row_of(pep::pep10::instructions, "XORX");

constexpr u8 word_bytes = 2;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("InstructionSelector: {} is not supported", what));
}

const pep::InstructionDefinition &load_row(ralloc::RegisterID reg) { return reg == register_a ? LDWA : LDWX; }
const pep::InstructionDefinition &store_row(ralloc::RegisterID reg) { return reg == register_a ? STWA : STWX; }
const pep::InstructionDefinition &not_row(ralloc::RegisterID reg) { return reg == register_a ? NOTA : NOTX; }

const pep::InstructionDefinition &arithmetic_row(ssa::Op op, ralloc::RegisterID reg) {
  const bool a = reg == register_a;
  switch (op) {
  case ssa::Op::Add: return a ? ADDA : ADDX;
  case ssa::Op::Sub: return a ? SUBA : SUBX;
  case ssa::Op::And: return a ? ANDA : ANDX;
  case ssa::Op::Or: return a ? ORA : ORX;
  case ssa::Op::Xor: return a ? XORA : XORX;
  case ssa::Op::Neg: return a ? NEGA : NEGX;
  default: unsupported(fmt::format("the operation {}", ssa::op_info(op).name));
  }
}

bool is_all_ones(const ssa::Function &fn, ssa::Ref ref) {
  const auto integer = ssa::integer_constant(fn, ref);
  return integer && (*integer & bits::mask(word_bytes)) == bits::mask(word_bytes);
}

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
  switch (ins.op.op) {
  // The frame layout already reserves an Alloc's memory.
  case ssa::Op::Alloc: [[fallthrough]];
  case ssa::Op::Nop: return;
  case ssa::Op::Add: [[fallthrough]];
  case ssa::Op::Sub: [[fallthrough]];
  case ssa::Op::Neg: [[fallthrough]];
  case ssa::Op::And: [[fallthrough]];
  case ssa::Op::Or: [[fallthrough]];
  case ssa::Op::Xor: [[fallthrough]];
  case ssa::Op::Copy: break;
  default: unsupported(fmt::format("the operation {}", ssa::op_info(ins.op.op).name));
  }
  if (ins.cls != ssa::ValueClass::I16)
    unsupported(fmt::format("the operation {} on a class other than i16", ssa::op_info(ins.op.op).name));

  const ssa::TmpID to = ins.to.tmp_id();
  // Place nothing for a known value, since we recompute it at each use.
  if (_info.base_offsets.find(to)) return;
  // Omit an instruction whose result has neither a register nor a label, since nothing reads it.
  else if (!_info.assignment.registers[to.value] && !_info.labels[to.value]) return;
  else if (ins.op.op != ssa::Op::Copy) select_arithmetic(ins, site);
  // Place nothing to copy undef, since any value will do.
  else if (ins.args[0] == ssa::undef) return;
  else if (const ralloc::RegisterID reg = _info.assignment.registers[to.value]) load(ins.args[0], reg);
  else store(ins.args[0], to, site);
}

void InstructionSelector::select_arithmetic(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::TmpID to = ins.to.tmp_id();
  ssa::Ref left = ins.args[0], right = ins.args[1];
  const bool is_xor = ins.op.op == ssa::Op::Xor;
  if (is_xor && is_all_ones(_info.fn, left)) std::swap(left, right);
  // NOT is unary, so drop the all-ones operand of the xor.
  const bool is_complement = is_xor && is_all_ones(_info.fn, right);
  if (is_complement) right = {};

  ScratchRegister work{_info.assignment.registers[to.value]};
  if (!work.reg) work.reg = dying_register(ins.args, site);
  if (!work.reg) work = scavenge_register(site);

  // Loading the left operand would overwrite a right operand in the work register, so swap them. A swapped sub computes
  // a - b as -b + a.
  bool negate = false;
  if (right && location_of(right).reg == work.reg) {
    std::swap(left, right);
    negate = ins.op.op == ssa::Op::Sub;
  }
  // No instruction reads two registers, so push a right operand held in one. Both operands may be the same temporary,
  // so push before negating.
  const ralloc::RegisterID right_reg = right ? location_of(right).reg : ralloc::RegisterID{};
  if (right_reg) push(right_reg);
  load(left, work.reg);
  if (negate) place(arithmetic_row(ssa::Op::Neg, work.reg));

  if (is_complement) place(not_row(work.reg));
  else if (!right) place(arithmetic_row(ssa::Op::Neg, work.reg));
  else {
    // Each push changes the offsets from SP, so locate the operand only now.
    const ValueLocation from = right_reg ? ValueLocation{{}, pep::AddrMode::S, word_immediate(0)} : location_of(right);
    place(arithmetic_row(negate ? ssa::Op::Add : ins.op.op, work.reg), from.mode, from.operand);
  }

  if (!_info.assignment.registers[to.value]) place(store_row(work.reg), pep::AddrMode::S, slot_location(to).operand);
  if (right_reg) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select(const ssa::Jump &jump) {
  if (jump.op != ssa::JumpOp::Ret) unsupported(fmt::format("the jump {}", ssa::jump_info(jump.op).name));
  else if (jump.arg && jump.arg != ssa::undef) load(jump.arg, register_a);
  if (_info.frame.size != 0) place(ADDSP, pep::AddrMode::I, word_immediate(_info.frame.size));
  place(RET);
}

ValueLocation InstructionSelector::location_of(ssa::Ref ref) const {
  // undef may be any value, so choose 0, as the interpreter does.
  if (ref == ssa::undef) return immediate_location(0);
  else if (const auto integer = ssa::integer_constant(_info.fn, ref)) return immediate_location(*integer);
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

ralloc::RegisterID InstructionSelector::dying_register(std::span<const ssa::Ref> operands, ssa::InsSite site) const {
  const std::span<const ssa::TmpID> live = _info.liveness.live_after(site);
  for (const ssa::Ref operand : operands) {
    if (!operand.is_tmp() || std::ranges::find(live, operand.tmp_id()) != live.end()) continue;
    else if (const ralloc::RegisterID reg = location_of(operand).reg) return reg;
  }
  return {};
}

InstructionSelector::ScratchRegister InstructionSelector::scavenge_register(ssa::InsSite site) {
  const std::span<const ssa::TmpID> live = _info.liveness.live_after(site);
  for (const ralloc::RegisterID reg : {register_a, register_x}) {
    const auto holds = [&](ssa::TmpID tmp) { return _info.assignment.registers[tmp.value] == reg; };
    if (std::ranges::none_of(live, holds)) return {reg};
  }
  push(register_a);
  return {.reg = register_a, .pushed = true};
}

void InstructionSelector::load(ssa::Ref ref, ralloc::RegisterID reg) {
  const ValueLocation from = location_of(ref);
  if (from.reg) copy_register(from.reg, reg);
  else place(load_row(reg), from.mode, from.operand);
}

void InstructionSelector::store(ssa::Ref ref, ssa::TmpID to, ssa::InsSite site) {
  if (ref == ssa::Ref::tmp(to)) return;
  const ValueLocation from = location_of(ref);
  if (from.reg) place(store_row(from.reg), pep::AddrMode::S, slot_location(to).operand);
  else {
    // Pep/10 stores only from a register, so load the value into one.
    const ScratchRegister scratch = scavenge_register(site);
    load(ref, scratch.reg);
    place(store_row(scratch.reg), pep::AddrMode::S, slot_location(to).operand);
    if (scratch.pushed) pop(scratch.reg);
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
  drop_word();
}

void InstructionSelector::drop_word() {
  place(ADDSP, pep::AddrMode::I, word_immediate(word_bytes));
  _pushed -= word_bytes;
}

void InstructionSelector::place(const pep::InstructionDefinition &row, pep::AddrMode mode, Operand operand) {
  _streamer.append_instruction(PepInstruction{.row = &row, .mode = mode, .operand = operand});
}

} // namespace pepp::tc::backend::pep10
