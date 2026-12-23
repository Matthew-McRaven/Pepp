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
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <variant>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
constexpr const auto &ADDA = *pep::row_of(pep::pep10::instructions, "ADDA");
constexpr const auto &ADDSP = *pep::row_of(pep::pep10::instructions, "ADDSP");
constexpr const auto &ADDX = *pep::row_of(pep::pep10::instructions, "ADDX");
constexpr const auto &ANDA = *pep::row_of(pep::pep10::instructions, "ANDA");
constexpr const auto &ANDX = *pep::row_of(pep::pep10::instructions, "ANDX");
constexpr const auto &ASLA = *pep::row_of(pep::pep10::instructions, "ASLA");
constexpr const auto &ASLX = *pep::row_of(pep::pep10::instructions, "ASLX");
constexpr const auto &ASRA = *pep::row_of(pep::pep10::instructions, "ASRA");
constexpr const auto &ASRX = *pep::row_of(pep::pep10::instructions, "ASRX");
constexpr const auto &BR = *pep::row_of(pep::pep10::instructions, "BR");
constexpr const auto &BRC = *pep::row_of(pep::pep10::instructions, "BRC");
constexpr const auto &BREQ = *pep::row_of(pep::pep10::instructions, "BREQ");
constexpr const auto &BRGE = *pep::row_of(pep::pep10::instructions, "BRGE");
constexpr const auto &BRGT = *pep::row_of(pep::pep10::instructions, "BRGT");
constexpr const auto &BRLE = *pep::row_of(pep::pep10::instructions, "BRLE");
constexpr const auto &BRLT = *pep::row_of(pep::pep10::instructions, "BRLT");
constexpr const auto &BRNE = *pep::row_of(pep::pep10::instructions, "BRNE");
constexpr const auto &CALL = *pep::row_of(pep::pep10::instructions, "CALL");
constexpr const auto &CPWA = *pep::row_of(pep::pep10::instructions, "CPWA");
constexpr const auto &CPWX = *pep::row_of(pep::pep10::instructions, "CPWX");
constexpr const auto &LDBA = *pep::row_of(pep::pep10::instructions, "LDBA");
constexpr const auto &LDBX = *pep::row_of(pep::pep10::instructions, "LDBX");
constexpr const auto &LDWA = *pep::row_of(pep::pep10::instructions, "LDWA");
constexpr const auto &LDWX = *pep::row_of(pep::pep10::instructions, "LDWX");
constexpr const auto &MOVFLGA = *pep::row_of(pep::pep10::instructions, "MOVFLGA");
constexpr const auto &MOVSPA = *pep::row_of(pep::pep10::instructions, "MOVSPA");
constexpr const auto &NEGA = *pep::row_of(pep::pep10::instructions, "NEGA");
constexpr const auto &NEGX = *pep::row_of(pep::pep10::instructions, "NEGX");
constexpr const auto &NOTA = *pep::row_of(pep::pep10::instructions, "NOTA");
constexpr const auto &NOTX = *pep::row_of(pep::pep10::instructions, "NOTX");
constexpr const auto &ORA = *pep::row_of(pep::pep10::instructions, "ORA");
constexpr const auto &ORX = *pep::row_of(pep::pep10::instructions, "ORX");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &ROLA = *pep::row_of(pep::pep10::instructions, "ROLA");
constexpr const auto &ROLX = *pep::row_of(pep::pep10::instructions, "ROLX");
constexpr const auto &RORA = *pep::row_of(pep::pep10::instructions, "RORA");
constexpr const auto &RORX = *pep::row_of(pep::pep10::instructions, "RORX");
constexpr const auto &STBA = *pep::row_of(pep::pep10::instructions, "STBA");
constexpr const auto &STBX = *pep::row_of(pep::pep10::instructions, "STBX");
constexpr const auto &STWA = *pep::row_of(pep::pep10::instructions, "STWA");
constexpr const auto &STWX = *pep::row_of(pep::pep10::instructions, "STWX");
constexpr const auto &SUBA = *pep::row_of(pep::pep10::instructions, "SUBA");
constexpr const auto &SUBSP = *pep::row_of(pep::pep10::instructions, "SUBSP");
constexpr const auto &SUBX = *pep::row_of(pep::pep10::instructions, "SUBX");
constexpr const auto &XORA = *pep::row_of(pep::pep10::instructions, "XORA");
constexpr const auto &XORX = *pep::row_of(pep::pep10::instructions, "XORX");

constexpr u32 word_bits = 8 * word_bytes;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("InstructionSelector: {} is not supported", what));
}

const pep::InstructionDefinition &load_row(ralloc::RegisterID reg, u8 bytes = word_bytes) {
  const bool a = reg == register_a;
  if (bytes == 1) return a ? LDBA : LDBX;
  else return a ? LDWA : LDWX;
}

const pep::InstructionDefinition &store_row(ralloc::RegisterID reg, u8 bytes = word_bytes) {
  const bool a = reg == register_a;
  if (bytes == 1) return a ? STBA : STBX;
  else return a ? STWA : STWX;
}

const pep::InstructionDefinition &not_row(ralloc::RegisterID reg) { return reg == register_a ? NOTA : NOTX; }

const pep::InstructionDefinition &asl_row(ralloc::RegisterID reg) { return reg == register_a ? ASLA : ASLX; }

const pep::InstructionDefinition &asr_row(ralloc::RegisterID reg) { return reg == register_a ? ASRA : ASRX; }

const pep::InstructionDefinition &rol_row(ralloc::RegisterID reg) { return reg == register_a ? ROLA : ROLX; }

const pep::InstructionDefinition &ror_row(ralloc::RegisterID reg) { return reg == register_a ? RORA : RORX; }

const pep::InstructionDefinition &compare_row(ralloc::RegisterID reg) { return reg == register_a ? CPWA : CPWX; }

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

// Returns the branch taken after CPWr if the predicate holds. Callers must pass eq, ne or a signed predicate.
const pep::InstructionDefinition &branch_row(ssa::Predicate predicate) {
  using enum ssa::Predicate;
  switch (predicate) {
  case Eq: return BREQ;
  case Ne: return BRNE;
  case Slt: return BRLT;
  case Sle: return BRLE;
  case Sgt: return BRGT;
  case Sge: return BRGE;
  default: throw std::logic_error("InstructionSelector: no branch tests the predicate alone");
  }
}

// Returns true for an unsigned predicate.
bool is_unsigned(ssa::Predicate predicate) {
  using enum ssa::Predicate;
  return predicate == Uge || predicate == Ugt || predicate == Ule || predicate == Ult;
}

// uge and ult test only C.
bool tests_carry(ssa::Predicate predicate) {
  return predicate == ssa::Predicate::Uge || predicate == ssa::Predicate::Ult;
}

// How to move the result of a comparison from N, Z and C into C alone.
struct FlagsToCarry {
  // The flags ORed into C.
  u8 mask = 0;
  // True to invert the copy of C in A before testing for a nonzero A.
  bool inverts_carry = false;
  // uge to branch if C is set, or ult if C is clear.
  ssa::Predicate predicate = ssa::Predicate::None;
};

// Returns how to move the predicate's result into C.
FlagsToCarry flags_to_carry(ssa::Predicate predicate) {
  using enum ssa::Predicate;
  using pep::uarch::csr_mask;
  using pep::uarch::StatusPosition;
  constexpr u8 n = csr_mask(StatusPosition::N), z = csr_mask(StatusPosition::Z), c = csr_mask(StatusPosition::C);
  switch (predicate) {
  case Slt: return {.mask = n, .predicate = Uge};
  case Sge: return {.mask = n, .predicate = Ult};
  case Sle: return {.mask = n | z, .predicate = Uge};
  case Sgt: return {.mask = n | z, .predicate = Ult};
  case Eq: return {.mask = z, .predicate = Uge};
  case Ne: return {.mask = z, .predicate = Ult};
  case Ule: return {.mask = z | c, .inverts_carry = true, .predicate = Uge};
  case Ugt: return {.mask = z | c, .inverts_carry = true, .predicate = Ult};
  default: throw std::logic_error("InstructionSelector: C already holds the result of the predicate");
  }
}

// Returns the class of a comparison's operands. Throws std::runtime_error unless they are integers of 16, 32 or 64
// bits.
ssa::ValueClass compared_class(const ssa::Operation &comparison) {
  const auto cls = ssa::value_class(comparison.type());
  if (!cls || !ssa::is_integer(*cls)) unsupported("a comparison of a type other than a 16-, 32- or 64-bit integer");
  return *cls;
}

// Returns the size of the class that a value of the type has in a temporary. Callers must not pass void.
u32 promoted_size(ssa::DataType type, const c::DataLayout &layout) {
  return ssa::size_of(ssa::promoted_class(type, layout).value());
}

// Returns true for a signed or unsigned type narrower than its promoted class. A caller extends an argument of such a
// type, and a callee extends such a result, so the receiver may read every bit of the class.
bool needs_extension(ssa::DataType type, const c::DataLayout &layout) {
  using namespace bits;
  const bool has_signedness = any(type.encoding & (ssa::Encoding::Signed | ssa::Encoding::Unsigned));
  return has_signedness && type.bits < 8 * promoted_size(type, layout);
}

bool is_all_ones(const ssa::Function &fn, ssa::Ref ref) {
  const auto integer = ssa::integer_constant(fn, ref);
  return integer && (*integer & bits::mask(word_bytes)) == bits::mask(word_bytes);
}

// Returns the number of bytes accessed by a load or store of at most a word.
u8 access_bytes(const ssa::Ins &ins) {
  const u32 bytes = ssa::load_store_size(ins);
  if (bytes > word_bytes) unsupported(fmt::format("a {} of {} bytes", ssa::op_info(ins.op.op).name, bytes));
  return bytes;
}

Immediate word_immediate(u64 value, Radix radix = Radix::UnsignedDecimal) {
  return {.value = value, .size = word_bytes, .radix = radix};
}

// Returns the byte offset of a wide value's word, counting from 0 at the least significant. Memory holds the most
// significant word first.
u32 word_offset(u32 size, u32 word) { return size - word_bytes - word * word_bytes; }

// Returns an immediate location for the low 16 bits of the integer.
ValueLocation immediate_location(i64 integer) {
  // Immediate::value takes a sign-extended bit pattern.
  const u64 result_bits = bits::sign_extend(static_cast<u64>(integer), word_bytes);
  return {{}, pep::AddrMode::I, word_immediate(result_bits, Radix::SignedDecimal)};
}

// Returns true if the location is an immediate 0.
bool is_zero(const ValueLocation &location) {
  const auto *immediate = std::get_if<Immediate>(&location.operand);
  return location.mode == pep::AddrMode::I && immediate && immediate->value == 0;
}

ValueLocation stack_top_location() { return {{}, pep::AddrMode::S, word_immediate(0)}; }

// Returns an immediate location for the label's address.
ValueLocation label_location(core::symbol::Entry *label) {
  return {{}, pep::AddrMode::I, SymbolReference{.target = {.symbol = label}, .size = word_bytes}};
}

// Returns the location of a pushed register. Callers must push A before X, and pass the count of any bytes they
// reserved afterward.
ValueLocation saved_register_location(ralloc::RegisterID reg, bool x_pushed, u32 reserved = 0) {
  const u32 offset = reg == register_a && x_pushed ? word_bytes : 0;
  return {{}, pep::AddrMode::S, word_immediate(reserved + offset)};
}

// Returns the location of the memory at an address. No mode addresses memory through A, so callers must first push an
// address held there.
ValueLocation memory_location(const ValueLocation &address) {
  if (address.is_slot_address) return {{}, pep::AddrMode::S, address.operand};
  else if (address.reg == register_x) return {{}, pep::AddrMode::X, word_immediate(0)};
  else if (address.mode == pep::AddrMode::I) return {{}, pep::AddrMode::D, address.operand};
  else if (address.mode == pep::AddrMode::S) return {{}, pep::AddrMode::SF, address.operand};
  else throw std::logic_error("InstructionSelector: no mode addresses memory through A");
}

// Returns the location of the memory X bytes past an address. Callers must first push an address held in a register.
ValueLocation indexed_memory_location(const ValueLocation &address) {
  if (address.is_slot_address) return {{}, pep::AddrMode::SX, address.operand};
  else if (address.mode == pep::AddrMode::I) return {{}, pep::AddrMode::X, address.operand};
  else if (address.mode == pep::AddrMode::S) return {{}, pep::AddrMode::SFX, address.operand};
  else throw std::logic_error("InstructionSelector: no mode indexes an address held in a register");
}

// Returns true for a slot address, symbol or integer.
bool is_known_address(const ValueLocation &address) {
  return address.is_slot_address || address.mode == pep::AddrMode::I;
}

// Above a count of 8, a shift of a pair by 16 minus the count in the opposite direction takes fewer steps.
constexpr bool reverses_pair_shift(u32 count) { return count > 8; }

// Returns true for a value in a slot, but not for a slot address.
bool is_slot_value(const ValueLocation &location) {
  return location.mode == pep::AddrMode::S && !location.is_slot_address;
}

// Returns a known address, or a memory operand in s, d or x mode, plus a byte offset. An integer sum wraps to 16 bits.
ValueLocation with_offset(ValueLocation address, u32 offset) {
  if (auto *integer = std::get_if<Immediate>(&address.operand))
    integer->value = bits::sign_extend(integer->value + offset, word_bytes);
  else std::get<SymbolReference>(address.operand).target.addend += offset;
  return address;
}

// Returns true if we copy a record or array by pieces instead of in a loop.
bool can_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size) {
  return is_known_address(source) && is_known_address(destination) && size <= 2 * word_bytes;
}

bool is_byval(const ssa::AbiParam &param) { return param.purpose == ssa::ArgumentPurpose::StructArgument; }

// Returns a case value of a switch as an i16, since 65535 and -1 are the same word.
i16 case_word(i64 value) { return static_cast<i16>(value); }
} // namespace

InstructionSelector::InstructionSelector(const FunctionLoweringInfo &info, Streamer<PepInstruction> &streamer)
    : _info(info), _streamer(streamer), _block_labels(info.fn.blocks.size()) {
  // The verifier rejects a jump to the start block, so only later blocks need a label.
  for (std::size_t i = 1; i < _block_labels.size(); ++i) _block_labels[i] = _streamer.context().local_symbol();
}

void InstructionSelector::select_function() {
  const ssa::Function &fn = _info.fn;

  if (fn.section.name) unsupported("a function in a non-default section");
  place_label(_streamer, _info.module.names.text(fn.name), fn.linkage);

  place_prologue();
  for (const ssa::Block *block : fn.blocks) {
    if (core::symbol::Entry *label = _block_labels[block->id]) _streamer.append_label(label);
    for (u32 i = 0; i <= block->ins.size(); ++i) select(ssa::InsSite{block, i});
  }
}

u32 InstructionSelector::size_in_bytes(ssa::InsSite site) {
  return trial_size_in_bytes([&] { select(site); });
}

u32 InstructionSelector::prologue_size_in_bytes() {
  return trial_size_in_bytes([&] { place_prologue(); });
}

u32 InstructionSelector::trial_size_in_bytes(const std::function<void()> &place_code) {
  const AsmbContext &ctx = _streamer.context();
  StreamerBase::Checkpoint trial(_streamer);
  const std::size_t first = ctx.lines().size(), first_label = _next_local_label;
  place_code();
  u32 ret = 0;
  // A label line has no size.
  for (const MachineIR *line : ctx.lines().subspan(first)) ret += static_cast<u32>(line->object_size(0).value_or(0));
  trial.rollback();
  _next_local_label = first_label;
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
    else if (argument_reg && _info.labels[param.value]) store_to_slot(argument_reg, param);
    // A stack argument is already in its slot, so only a parameter with a register needs a load.
    else if (param_reg) place(load_row(param_reg), pep::AddrMode::S, slot_location(param).operand);
  }
}

void InstructionSelector::select(ssa::InsSite site) {
  if (site.index == site.block->ins.size()) return select(site.block->jump, site);
  const ssa::Ins &ins = site.block->ins[site.index];
  switch (ins.op.op) {
  // The frame layout already reserves an Alloc's memory.
  case ssa::Op::Alloc: [[fallthrough]];
  case ssa::Op::Nop: return;
  // A store or blit has no result, and a call must run even if nothing reads its value, so select all three before the
  // checks below.
  case ssa::Op::Store: return select_store(ins, site);
  case ssa::Op::Blit: return select_blit(ins, site);
  case ssa::Op::Call: return select_call(ins, site);
  case ssa::Op::Load: [[fallthrough]];
  case ssa::Op::Add: [[fallthrough]];
  case ssa::Op::Sub: [[fallthrough]];
  case ssa::Op::Neg: [[fallthrough]];
  case ssa::Op::And: [[fallthrough]];
  case ssa::Op::Or: [[fallthrough]];
  case ssa::Op::Xor: [[fallthrough]];
  case ssa::Op::Cmp: [[fallthrough]];
  case ssa::Op::Ext: [[fallthrough]];
  case ssa::Op::Trunc: [[fallthrough]];
  case ssa::Op::Shl: [[fallthrough]];
  case ssa::Op::Shr: [[fallthrough]];
  case ssa::Op::Sar: [[fallthrough]];
  case ssa::Op::Copy: break;
  default: unsupported(fmt::format("the operation {}", ssa::op_info(ins.op.op).name));
  }
  const bool wider_than_word = ssa::size_of(ins.cls) > word_bytes;
  const bool is_move = ins.op.op == ssa::Op::Copy || ins.op.op == ssa::Op::Load;
  const bool is_shift = ins.op.op == ssa::Op::Shl || ins.op.op == ssa::Op::Shr || ins.op.op == ssa::Op::Sar;
  // Select moves of every class. Select arithmetic, logic, conversions and shifts only on integers.
  if (wider_than_word && !is_move && (!ssa::is_wide(ins.cls) || ins.op.op == ssa::Op::Cmp))
    unsupported(fmt::format("the operation {} on the class {}", ssa::op_info(ins.op.op).name, ssa::to_string(ins.cls)));

  const ssa::TmpID to = ins.to.tmp_id();
  // Place nothing for a known value, since we recompute it at each use.
  if (_info.base_offsets.find(to)) return;
  // Omit an instruction whose result has neither a register nor a label, since nothing reads it. If it is a volatile
  // load, keep it for the memory access.
  else if (!_info.assignment.registers[to.value] && !_info.labels[to.value] && !ssa::is_volatile(ins.op)) return;
  else if (ins.op.op == ssa::Op::Load && ssa::load_store_size(ins) > word_bytes) select_wide_access(ins, site);
  else if (ins.op.op == ssa::Op::Load) select_load(ins, site);
  else if (ins.op.op == ssa::Op::Cmp) select_cmp(ins, site);
  else if (ins.op.op == ssa::Op::Ext) select_ext(ins, site);
  else if (ins.op.op == ssa::Op::Trunc) select_wide_copy(ins, site);
  else if (is_shift) select_shift(ins, site);
  else if (!is_move && wider_than_word) select_wide_arithmetic(ins, site);
  else if (!is_move) select_arithmetic(ins, site);
  // Place nothing to copy undef, since any value will do.
  else if (ins.args[0] == ssa::undef) return;
  else if (wider_than_word) select_wide_copy(ins, site);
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

  const ScratchRegister work = work_register(ins, site);

  // Swap the operands if the right one is a slot address, which no instruction reads, or is in the work register, which
  // loading the left one overwrites. Keep the order if the left one is a slot address. A swapped sub computes a - b as
  // -b + a.
  bool negate = false;
  if (right && !location_of(left).is_slot_address &&
      (location_of(right).is_slot_address || location_of(right).reg == work.reg)) {
    std::swap(left, right);
    negate = ins.op.op == ssa::Op::Sub;
  }
  const ValueLocation right_location = right ? location_of(right) : ValueLocation{};
  // Both operands are slot addresses if the right one still is, so computing it in the work register overwrites
  // neither.
  if (right_location.is_slot_address) load(right, work.reg);
  // No instruction reads two registers, so push a right operand held in one. Both operands may be the same temporary,
  // so push before negating.
  const ralloc::RegisterID right_reg = right_location.is_slot_address ? work.reg : right_location.reg;
  if (right_reg) push(right_reg);
  load(left, work.reg);
  if (negate) place(arithmetic_row(ssa::Op::Neg, work.reg));

  if (is_complement) place(not_row(work.reg));
  else if (!right) place(arithmetic_row(ssa::Op::Neg, work.reg));
  else {
    // Each push changes the offsets from SP, so locate the operand only now.
    const ValueLocation from = right_reg ? stack_top_location() : location_of(right);
    place(arithmetic_row(negate ? ssa::Op::Add : ins.op.op, work.reg), from.mode, from.operand);
  }

  if (!_info.assignment.registers[to.value]) store_to_slot(work.reg, to);
  if (right_reg) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_wide_arithmetic(const ssa::Ins &ins, ssa::InsSite site) {
  const bool is_neg = ins.op.op == ssa::Op::Neg;
  const ssa::Op op = is_neg ? ssa::Op::Sub : ins.op.op;
  const ssa::Ref left = is_neg ? ssa::zero_con : ins.args[0], right = is_neg ? ins.args[0] : ins.args[1];

  // Every operand is in a slot or is an immediate, so one register is enough.
  const ScratchRegister work = scavenge_register(site);
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  // The result may share a slot with an operand, so store a word only after reading that word of both operands. Add and
  // sub pass C to the next word, so code placed between words must keep C.
  for (u32 word = 0; word < words; ++word) {
    // Locate the words only now, since a push moves SP.
    const ValueLocation from_left = word_location(left, word), from_right = word_location(right, word);
    const bool is_last = word + 1 == words;
    if (word != 0 && op == ssa::Op::Add) place_add_with_carry(work.reg, from_left, from_right, is_last);
    else if (word != 0 && op == ssa::Op::Sub) place_sub_with_borrow(work.reg, from_left, from_right, is_last);
    else {
      place(load_row(work.reg), from_left.mode, from_left.operand);
      place(arithmetic_row(op, work.reg), from_right.mode, from_right.operand);
    }
    place_word(store_row(work.reg), ins.to, word);
  }
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::place_add_with_carry(ralloc::RegisterID work, const ValueLocation &left,
                                               const ValueLocation &right, bool is_last) {
  // Rotate C into a zeroed register.
  place(load_row(work), pep::AddrMode::I, word_immediate(0));
  place(rol_row(work));
  place(arithmetic_row(ssa::Op::Add, work), left.mode, left.operand);
  if (is_last) place(arithmetic_row(ssa::Op::Add, work), right.mode, right.operand);
  else {
    // A carry in wraps only a left word of 0xFFFF. The sum then equals the right word, and C is already set.
    core::symbol::Entry *carried = next_local_label(), *done = next_local_label();
    place_branch(BRC, carried);
    place(arithmetic_row(ssa::Op::Add, work), right.mode, right.operand);
    place_branch(BR, done);
    _streamer.append_label(carried);
    place(load_row(work), right.mode, right.operand);
    _streamer.append_label(done);
  }
}

void InstructionSelector::place_sub_with_borrow(ralloc::RegisterID work, const ValueLocation &left,
                                                const ValueLocation &right, bool is_last) {
  place(load_row(work), left.mode, left.operand);
  core::symbol::Entry *subtract = next_local_label(), *done = nullptr;
  // C is clear after a borrow from the previous word.
  place_branch(BRC, subtract);
  place(arithmetic_row(ssa::Op::Sub, work), pep::AddrMode::I, word_immediate(1));
  if (!is_last) {
    // A borrow in wraps only a left word of 0. The difference then equals the complement of the right word, and C is
    // already clear.
    done = next_local_label();
    place_branch(BRC, subtract);
    place(load_row(work), right.mode, right.operand);
    place(not_row(work));
    place_branch(BR, done);
  }
  _streamer.append_label(subtract);
  place(arithmetic_row(ssa::Op::Sub, work), right.mode, right.operand);
  if (done) _streamer.append_label(done);
}

void InstructionSelector::select_load(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::TmpID to = ins.to.tmp_id();
  const u8 bytes = access_bytes(ins);
  const ssa::Ref pointer = ins.args[0];
  const ScratchRegister work = work_register(ins, site);
  const bool pointer_pushed = location_of(pointer).reg == register_a;
  if (pointer_pushed) push(register_a);
  // Locate the address only now, since pushes move SP.
  const ValueLocation from = memory_location(pointer_pushed ? stack_top_location() : location_of(pointer));
  place(load_row(work.reg, bytes), from.mode, from.operand);
  if (bytes == 1 && ins.op.type().encoding == ssa::Encoding::Signed) place_sign_extension(work.reg);
  // An unread volatile load has no slot.
  if (!_info.assignment.registers[to.value] && _info.labels[to.value]) {
    place_word(store_row(work.reg), ins.to, 0);
    place_high_words(ins, work.reg, 1);
  }
  if (pointer_pushed) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_cmp(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::TmpID to = ins.to.tmp_id();
  ssa::Predicate predicate =
      select_comparison(compared_class(ins.op), ins.op.predicate(), ins.args[0], ins.args[1], site);
  // work_register() may push A, which keeps the flags.
  const ScratchRegister work = work_register(ins, site);
  // place_flags_to_carry() overwrites A, so push a value held there. The pop keeps C.
  const bool a_pushed = !tests_carry(predicate) && work.reg != register_a && is_register_used(register_a, site);
  if (a_pushed) push(register_a);
  predicate = place_flags_to_carry(predicate);
  if (a_pushed) pop(register_a);
  // Rotate C into a zeroed register, and flip the 0 or 1 for ult, which holds if C is clear.
  place(load_row(work.reg), pep::AddrMode::I, word_immediate(0));
  place(rol_row(work.reg));
  if (predicate == ssa::Predicate::Ult)
    place(arithmetic_row(ssa::Op::Xor, work.reg), pep::AddrMode::I, word_immediate(1));
  if (!_info.assignment.registers[to.value]) store_to_slot(work.reg, to);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_store(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::Ref value = ins.args[0];
  // Place nothing to store undef, since any value will do. If volatile, the store must still access memory.
  if (value == ssa::undef && !ssa::is_volatile(ins.op)) return;
  else if (ssa::load_store_size(ins) > word_bytes) return select_wide_access(ins, site);
  const u8 bytes = access_bytes(ins);

  const ssa::Ref pointer = ins.args[1];
  const ScratchRegister work = register_for_value(value, site);
  // Push the pointer if it is in A, or if loading the value would overwrite it.
  const ralloc::RegisterID pointer_reg = location_of(pointer).reg;
  const bool pointer_pushed = pointer_reg == register_a || (pointer_reg == work.reg && !location_of(value).reg);
  if (pointer_pushed) push(pointer_reg);
  load(value, work.reg);
  // Locate the address only now, since pushes move SP.
  const ValueLocation to = memory_location(pointer_pushed ? stack_top_location() : location_of(pointer));
  place(store_row(work.reg, bytes), to.mode, to.operand);
  if (pointer_pushed) drop_word();
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_wide_access(const ssa::Ins &ins, ssa::InsSite site) {
  const bool is_load = ins.op.op == ssa::Op::Load;
  const ssa::Ref pointer = ins.args[is_load ? 0 : 1];
  if (is_known_address(location_of(pointer))) {
    const ScratchRegister work = scavenge_register(site);
    // Locate the address only now, since a push moves SP.
    place_word_moves(ins, work.reg, memory_location(location_of(pointer)));
    if (work.pushed) pop(work.reg);
  } else {
    // No mode indexes by A, so hold the pointer in X and copy each word with A.
    const ralloc::RegisterID pointer_reg = location_of(pointer).reg;
    const bool a_pushed = pointer_reg == register_a || is_register_used(register_a, site);
    const bool x_pushed = pointer_reg != register_x && is_register_used(register_x, site);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);
    if (pointer_reg != register_x) {
      // Locate the pointer only now, since pushes move SP.
      const ValueLocation from = pointer_reg ? saved_register_location(pointer_reg, x_pushed) : location_of(pointer);
      place(LDWX, from.mode, from.operand);
    }
    place_word_moves(ins, register_a, memory_location({register_x}));
    if (x_pushed) restore(register_x, site);
    if (a_pushed) restore(register_a, site);
  }
}

void InstructionSelector::place_word_moves(const ssa::Ins &ins, ralloc::RegisterID work, const ValueLocation &memory) {
  const u32 size = ssa::load_store_size(ins);
  if (ins.op.op == ssa::Op::Store) return place_word_stores(ins.args[0], size, memory, work);

  for (u32 word = 0; word < size / word_bytes; ++word) {
    const ValueLocation piece = with_offset(memory, word_offset(size, word));
    // An unread volatile load has no slot.
    if (_info.labels[ins.to.index]) place_move(work, piece, word_location(ins.to, word), word_bytes);
    else place(load_row(work), piece.mode, piece.operand);
  }
  // The loop leaves the highest loaded word in the register, where place_high_words() expects it.
  if (_info.labels[ins.to.index]) place_high_words(ins, work, size / word_bytes);
}

void InstructionSelector::place_word_stores(ssa::Ref value, u32 size, const ValueLocation &memory,
                                            ralloc::RegisterID work) {
  for (u32 word = 0; word < size / word_bytes; ++word)
    place_move(work, word_location(value, word), with_offset(memory, word_offset(size, word)), word_bytes);
}

void InstructionSelector::select_wide_copy(const ssa::Ins &ins, ssa::InsSite site) {
  if (ins.args[0] == ins.to) return;
  // Only the result of a trunc to i16 can be in a register.
  else if (const ralloc::RegisterID reg = _info.assignment.registers[ins.to.tmp_id().value])
    return place_word(load_row(reg), ins.args[0], 0);

  const ScratchRegister work = scavenge_register(site);
  for (u32 word = 0; word < ssa::size_of(ins.cls) / word_bytes; ++word)
    place_move(work.reg, word_location(ins.args[0], word), word_location(ins.to, word), word_bytes);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_ext(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::TmpID to = ins.to.tmp_id();
  const ssa::Ref operand = ins.args[0];
  const ssa::DataType type = ins.op.type();
  const u32 source_words = type.bits == 32 ? 2 : 1;
  const ScratchRegister work = work_register(ins, site);
  if (source_words == 2) {
    for (u32 word = 0; word < source_words; ++word)
      place_move(work.reg, word_location(operand, word), word_location(ins.to, word), word_bytes);
  } else {
    if (type.bits == 8) {
      load_low_byte(operand, work.reg);
      if (type.encoding == ssa::Encoding::Signed) place_sign_extension(work.reg);
    } else load(operand, work.reg);
    // Store the low word of a result that has no register.
    if (!_info.assignment.registers[to.value]) place_word(store_row(work.reg), ins.to, 0);
  }
  place_high_words(ins, work.reg, source_words);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_shift(const ssa::Ins &ins, ssa::InsSite site) {
  const std::optional<i64> constant = ssa::integer_constant(_info.fn, ins.args[1]);
  // expand_libcalls turns a shift by a variable count into a call.
  if (!constant) unsupported("a shift by a variable count");
  // A shift by the operand's width or more has an undefined result, so any value will do. The cast to u64 makes a
  // negative count exceed every width.
  if (static_cast<u64>(*constant) >= 8 * ssa::size_of(ins.cls)) return;
  const u32 count = static_cast<u32>(*constant);
  if (ssa::size_of(ins.cls) > word_bytes) return select_wide_shift(ins, site, count);

  const ssa::TmpID to = ins.to.tmp_id();
  const ssa::Ref operand = ins.args[0];
  const ScratchRegister work = work_register(ins, site);
  // Locate the operand only now, since a push moves SP.
  const ValueLocation from = location_of(operand);
  // place_shifted_word() reads only memory and immediates, so use load() for a register or stack address.
  if (from.reg || from.is_slot_address) {
    load(operand, work.reg);
    if (count != 0) place_shift(ins.op.op, work.reg, count);
  } else place_shifted_word(ins.op.op, from, work.reg, count);
  if (!_info.assignment.registers[to.value]) store_to_slot(work.reg, to);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_wide_shift(const ssa::Ins &ins, ssa::InsSite site, u32 count) {
  const ssa::Ref operand = ins.args[0];
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  const u32 word_shift = count / word_bits, bit_shift = count % word_bits;
  // Result words that receive no operand bits are 0 or copies of the sign.
  const u32 source_words = words - word_shift;
  const bool is_left = ins.op.op == ssa::Op::Shl;
  const bool needs_pair = bit_shift != 0 && source_words > 1;

  ScratchRegister work{register_a};
  bool a_pushed = false, x_pushed = false;
  if (needs_pair) {
    a_pushed = is_register_used(register_a, site);
    x_pushed = is_register_used(register_x, site);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);
  } else work = scavenge_register(site);

  // The result may share the operand's slot, so store from the high word down for shl and from the low word up for shr
  // and sar.
  const auto result_word = [&](u32 i) { return is_left ? words - 1 - i : i; };
  for (u32 i = 0; i < source_words; ++i) {
    const u32 word = result_word(i), source = is_left ? word - word_shift : word + word_shift;
    if (needs_pair && i + 1 < source_words)
      work.reg = place_pair_shift(ins.op.op, operand, is_left ? source - 1 : source, bit_shift);
    else if (needs_pair && !reverses_pair_shift(bit_shift)) {
      // The previous iteration already computed this word in the other register.
      work.reg = work.reg == register_a ? register_x : register_a;
      if (ins.op.op == ssa::Op::Shr) {
        const u64 kept = bits::mask(word_bytes) >> bit_shift;
        place(arithmetic_row(ssa::Op::And, work.reg), pep::AddrMode::I, word_immediate(kept, Radix::Hexadecimal));
      }
    } else place_shifted_word(ins.op.op, word_location(operand, source), work.reg, bit_shift);
    place_word(store_row(work.reg), ins.to, word);
  }

  // The remaining words of a sar are copies of the last word's sign, and the register still holds that word.
  if (word_shift != 0) {
    if (ins.op.op != ssa::Op::Sar) place(load_row(work.reg), pep::AddrMode::I, word_immediate(0));
    // After a shift by 15, every bit of the word is already a copy of the sign.
    else if (bit_shift != word_bits - 1) place_sign_copies(work.reg);
    for (u32 i = source_words; i < words; ++i) place_word(store_row(work.reg), ins.to, result_word(i));
  }

  if (x_pushed) restore(register_x, site);
  if (a_pushed) restore(register_a, site);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::place_shifted_word(ssa::Op op, const ValueLocation &from, ralloc::RegisterID reg, u32 count) {
  if (op == ssa::Op::Shr && count >= 8 && count <= 14 && is_slot_value(from)) {
    // A slot holds the high byte of a word at offset 0. LDBr loads it with a zero sign bit, so ASRr finishes the shift
    // without an ANDr. A shift by 15 is shorter as a rotation.
    place(load_row(reg, 1), from.mode, from.operand);
    if (count > 8) place_shift(ssa::Op::Sar, reg, count - 8);
  } else {
    place(load_row(reg), from.mode, from.operand);
    if (count != 0) place_shift(op, reg, count);
  }
}

ralloc::RegisterID InstructionSelector::place_pair_shift(ssa::Op op, ssa::Ref value, u32 low_word, u32 count) {
  const bool is_reversed = reverses_pair_shift(count);
  const bool goes_left = (op == ssa::Op::Shl) != is_reversed;
  place_word(load_row(register_a), value, low_word + 1);
  place_word(load_row(register_x), value, low_word);
  for (u32 step = 0; step < (is_reversed ? word_bits - count : count); ++step) {
    place(goes_left ? asl_row(register_x) : asr_row(register_a));
    place(goes_left ? rol_row(register_a) : ror_row(register_x));
  }
  return goes_left ? register_a : register_x;
}

void InstructionSelector::place_shift(ssa::Op op, ralloc::RegisterID reg, u32 count) {
  if (op == ssa::Op::Sar && count == word_bits - 1) return place_sign_copies(reg);

  // A rotation passes through C, so it cycles 17 bits. A large shl or shr takes fewer instructions as a rotation in the
  // opposite direction. shr reaches that point first, since its ASRr form also needs an ANDr.
  const bool rotates = (op == ssa::Op::Shl && count > 10) || (op == ssa::Op::Shr && count > 8);
  const pep::InstructionDefinition &row =
      op == ssa::Op::Shl ? (rotates ? ror_row(reg) : asl_row(reg)) : (rotates ? rol_row(reg) : asr_row(reg));
  for (u32 step = 0; step < (rotates ? word_bits + 1 - count : count); ++step) place(row);

  // Clear the vacated bits. ASRr fills them with the sign bit, and a rotation fills them with the bits it wraps around,
  // including the incoming C.
  if (op == ssa::Op::Shr || rotates) {
    const u64 ones = bits::mask(word_bytes), kept = op == ssa::Op::Shl ? ones << count : ones >> count;
    place(arithmetic_row(ssa::Op::And, reg), pep::AddrMode::I, word_immediate(kept & ones, Radix::Hexadecimal));
  }
}

void InstructionSelector::place_sign_extension(ralloc::RegisterID reg) {
  const Immediate sign_bit = word_immediate(0x80, Radix::Hexadecimal);
  place(arithmetic_row(ssa::Op::Xor, reg), pep::AddrMode::I, sign_bit);
  place(arithmetic_row(ssa::Op::Sub, reg), pep::AddrMode::I, sign_bit);
}

void InstructionSelector::place_sign_copies(ralloc::RegisterID reg) {
  // ASLr moves the sign into C, which LDWr keeps.
  place(asl_row(reg));
  place(load_row(reg), pep::AddrMode::I, word_immediate(0));
  place(rol_row(reg));
  place(arithmetic_row(ssa::Op::Neg, reg));
}

void InstructionSelector::place_high_words(const ssa::Ins &ins, ralloc::RegisterID work, u32 first_word) {
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  if (first_word >= words) return;
  else if (ins.op.type().encoding == ssa::Encoding::Signed) place_sign_copies(work);
  else place(load_row(work), pep::AddrMode::I, word_immediate(0));

  for (u32 word = first_word; word < words; ++word) place_word(store_row(work), ins.to, word);
}

void InstructionSelector::select_blit(const ssa::Ins &ins, ssa::InsSite site) {
  const u32 size = ins.op.size();
  const ssa::Ref source = ins.args[0], destination = ins.args[1];
  if (can_copy_by_pieces(location_of(source), location_of(destination), size)) {
    const ScratchRegister work = scavenge_register(site);
    // Locate the addresses only now, since a push moves SP.
    place_copy_by_pieces(location_of(source), location_of(destination), size, work.reg);
    if (work.pushed) pop(work.reg);
  } else {
    // The loop overwrites A and X, so push either one that holds an address or a value live after the site.
    const ralloc::RegisterID source_reg = location_of(source).reg, destination_reg = location_of(destination).reg;
    const auto must_push = [&](ralloc::RegisterID reg) {
      return reg == source_reg || reg == destination_reg || is_register_used(reg, site);
    };
    const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);

    // Locate the addresses only now, since pushes move SP.
    const auto locate = [&](ssa::Ref address) {
      const ValueLocation location = location_of(address);
      // We pushed each register holding an address, so read the address from the pushed word.
      if (location.reg) return saved_register_location(location.reg, x_pushed);
      else return location;
    };
    place_copy_loop(locate(source), locate(destination), size);
    if (x_pushed) restore(register_x, site);
    if (a_pushed) restore(register_a, site);
  }
}

void InstructionSelector::place_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size,
                                               ralloc::RegisterID work) {
  for (u32 offset = 0; offset < size; offset += word_bytes) {
    const u8 bytes = std::min<u32>(size - offset, word_bytes);
    const ValueLocation from = memory_location(with_offset(source, offset));
    const ValueLocation to = memory_location(with_offset(destination, offset));
    place_move(work, from, to, bytes);
  }
}

void InstructionSelector::place_copy_loop(const ValueLocation &source, const ValueLocation &destination, u32 size) {
  const ValueLocation from = indexed_memory_location(source), to = indexed_memory_location(destination);

  // Copy from the end, so that the loop needs no compare. For odd and even sizes, the SUBX after the word at offset 0
  // borrows and ends the loop.
  const bool odd = size % word_bytes;
  place(LDWX, pep::AddrMode::I, word_immediate(size - (odd ? 1 : word_bytes)));
  if (odd) {
    place_move(register_a, from, to, 1);
    if (size > 1) place(SUBX, pep::AddrMode::I, word_immediate(word_bytes));
  }
  const u32 words = size / word_bytes;
  if (words == 1) place_move(register_a, from, to, word_bytes);
  else if (words > 1) {
    core::symbol::Entry *loop = next_local_label();
    _streamer.append_label(loop);
    place_move(register_a, from, to, word_bytes);
    place(SUBX, pep::AddrMode::I, word_immediate(word_bytes));
    place_branch(BRC, loop);
  }
}

void InstructionSelector::place_move(ralloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to,
                                     u8 bytes) {
  place(load_row(reg, bytes), from.mode, from.operand);
  place(store_row(reg, bytes), to.mode, to.operand);
}

void InstructionSelector::select_call(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::CallSite &call = _info.fn.calls[ins.args[1].index];
  const std::span<const ssa::AbiParam> params = call.signature.params;
  const c::DataLayout &layout = _info.module.layout;
  const ValueLocation callee = location_of(ins.args[0]);
  if (callee.is_slot_address) unsupported("a call to a stack address");
  const bool is_indirect = callee.mode != pep::AddrMode::I;
  const ArgumentLocations locations = locate_arguments(call.signature, _info.module);
  const ssa::TypeID result_type = call.signature.result.aggregate;
  const bool result_in_memory = returns_in_memory(call.signature, layout);
  // True if the code before CALL needs A to copy a byval argument, pass the hidden result pointer, or copy SP to X.
  const bool uses_a_before_call = is_indirect || result_in_memory || std::ranges::any_of(params, is_byval);
  const bool arrives_in_a = !call.args.empty() && locations.arguments[0].reg == register_a;
  const ralloc::RegisterID first_argument_reg = arrives_in_a ? location_of(call.args[0]).reg : ralloc::RegisterID{};
  // The code before CALL may overwrite A and X. If it needs A, push the register holding the first argument, and load A
  // from the pushed word just before CALL.
  const ralloc::RegisterID reload_reg = uses_a_before_call ? first_argument_reg : ralloc::RegisterID{};

  // The callee may overwrite A and X. A push keeps both, so arguments remain readable there.
  // CALL cannot read a register, so also push a register holding the pointer.
  const auto must_push = [&](ralloc::RegisterID reg) {
    return reg == reload_reg || reg == callee.reg || is_register_used(reg, site);
  };
  const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
  if (a_pushed) push(register_a);
  if (x_pushed) push(register_x);

  // The callee writes through the hidden pointer even if nothing reads the result, so reserve memory above the
  // arguments.
  const bool discards_result = result_in_memory && (!ins.to || !_info.labels[ins.to.index]);
  u32 discarded_result_bytes = 0;
  if (discards_result) {
    const u32 size = result_type ? _info.module.types.at(result_type.value).layout.size
                                 : promoted_size(call.signature.result.type, layout);
    discarded_result_bytes = bits::align_up(size, word_bytes);
  }
  // CALL indexes only by X, and MOVSPA writes only A, so a call through a pointer copies SP to X through a scratch
  // word.
  const u32 scratch_offset = locations.stack_bytes + discarded_result_bytes;
  const u32 reserved_bytes = scratch_offset + (is_indirect ? word_bytes : 0);
  reserve_bytes(reserved_bytes);
  // Any word will do for an undef argument that needs no extension. For one that does, location_of() supplies an
  // extended 0.
  const auto needs_placement = [&](std::size_t i) {
    return call.args[i] != ssa::undef || needs_extension(params[i].type, layout);
  };
  const auto needs_store = [&](std::size_t i) { return !locations.arguments[i].reg && needs_placement(i); };
  const auto store_argument = [&](std::size_t i, ralloc::RegisterID reg) {
    place(store_row(reg), pep::AddrMode::S, word_immediate(locations.arguments[i].stack_offset));
  };
  // Store stack arguments already in registers first, since the loads below overwrite A or X.
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (const ralloc::RegisterID reg = location_of(call.args[i]).reg; reg && needs_store(i)) store_argument(i, reg);

  // Keep a first argument in A by loading the stack arguments into X, unless the code before CALL reloads A anyway.
  const ralloc::RegisterID work = first_argument_reg == register_a && !uses_a_before_call ? register_x : register_a;
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (needs_store(i) && !is_byval(params[i]) && !location_of(call.args[i]).reg) {
      const u32 size = promoted_size(params[i].type, layout);
      if (size <= word_bytes) {
        load(call.args[i], work);
        store_argument(i, work);
      } else {
        const ValueLocation to{{}, pep::AddrMode::S, word_immediate(locations.arguments[i].stack_offset)};
        place_word_stores(call.args[i], size, to, work);
      }
    }
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (is_byval(params[i]) && call.args[i] != ssa::undef) {
      const u32 size = _info.module.types.at(params[i].aggregate.value).layout.size;
      place_byval_copy(call.args[i], size, locations.arguments[i].stack_offset);
    }
  if (result_in_memory) {
    // A record's temporary holds the address of the result, but a wide scalar's slot holds the result itself.
    if (discards_result) place_stack_address(word_immediate(locations.stack_bytes));
    else if (result_type) load(ins.to, register_a);
    else place_stack_address(slot_location(ins.to.tmp_id()).operand);
    // locate_arguments() reserves stack offset 0 for the hidden pointer.
    place(store_row(register_a), pep::AddrMode::S, word_immediate(0));
  }
  if (is_indirect) {
    // Copy SP to X before loading the first argument, since the copy overwrites A.
    place(MOVSPA);
    place(store_row(register_a), pep::AddrMode::S, word_immediate(scratch_offset));
    place(load_row(register_x), pep::AddrMode::S, word_immediate(scratch_offset));
  }
  if (reload_reg) {
    const ValueLocation saved = saved_register_location(reload_reg, x_pushed, reserved_bytes);
    place(load_row(register_a), saved.mode, saved.operand);
  } else if (arrives_in_a && needs_placement(0)) load(call.args[0], register_a);

  if (is_indirect) {
    // Locate the pointer only now, since pushes and the reservation move SP. X holds SP, so an indexed CALL jumps to
    // the address stored at that SP offset.
    const ValueLocation pointer =
        callee.reg ? saved_register_location(callee.reg, x_pushed, reserved_bytes) : location_of(ins.args[0]);
    place(CALL, pep::AddrMode::X, pointer.operand);
  } else place(CALL, callee.mode, callee.operand);
  drop_bytes(reserved_bytes);
  if (ins.to && !result_in_memory) {
    const ssa::TmpID to = ins.to.tmp_id();
    if (const ralloc::RegisterID reg = _info.assignment.registers[to.value]) copy_register(register_a, reg);
    else if (_info.labels[to.value] && ssa::size_of(ins.cls) <= word_bytes) store_to_slot(register_a, to);
    else if (_info.labels[to.value]) {
      // A 4-byte result arrives with its low word in A and its high word in X.
      place_word(store_row(register_a), ins.to, 0);
      place_word(store_row(register_x), ins.to, 1);
    }
  }
  if (x_pushed) restore(register_x, site);
  if (a_pushed) restore(register_a, site);
}

void InstructionSelector::place_byval_copy(ssa::Ref argument, u32 size, u32 stack_offset) {
  ValueLocation from = location_of(argument);
  // select_call() stored a register-held address at the stack offset, so read it there. The copy loop overwrites that
  // word last.
  if (from.reg) from = {{}, pep::AddrMode::S, word_immediate(stack_offset)};
  const ValueLocation to{{}, pep::AddrMode::S, word_immediate(stack_offset), true};
  if (can_copy_by_pieces(from, to, size)) place_copy_by_pieces(from, to, size, register_a);
  else place_copy_loop(from, to, size);
}

void InstructionSelector::place_result_copy(ssa::Ref address) {
  const u32 size = _info.module.types.at(_info.fn.signature.result.aggregate.value).layout.size;
  const ralloc::RegisterID reg = location_of(address).reg;
  if (reg) push(reg);
  // Locate the addresses only now, since a push moves SP.
  const ValueLocation from = reg ? stack_top_location() : location_of(address);
  place_copy_loop(from, hidden_pointer_location(), size);
  if (reg) drop_word();
}

ValueLocation InstructionSelector::hidden_pointer_location() const {
  const u32 offset = _info.frame.size + return_address_bytes + _pushed;
  return {{}, pep::AddrMode::S, word_immediate(offset)};
}

void InstructionSelector::place_return_value(ssa::Ref value) {
  const ssa::Signature &signature = _info.fn.signature;
  if (signature.result.aggregate) return place_result_copy(value);

  const u32 size = promoted_size(signature.result.type, _info.module.layout);
  if (returns_in_memory(signature, _info.module.layout)) {
    // No mode addresses memory through A, so hold the hidden pointer in X.
    const ValueLocation pointer = hidden_pointer_location();
    place(LDWX, pointer.mode, pointer.operand);
    place_word_stores(value, size, memory_location({register_x}), register_a);
  } else if (size > word_bytes) {
    place_word(LDWX, value, 1);
    place_word(LDWA, value, 0);
  } else load(value, register_a);
}

void InstructionSelector::select(const ssa::Jump &jump, ssa::InsSite site) {
  const ssa::Function &fn = _info.fn;
  const u32 next_id = site.block->id + 1;
  const ssa::Block *next = next_id < fn.blocks.size() ? fn.blocks[next_id] : nullptr;
  switch (jump.op) {
  case ssa::JumpOp::Ret:
    // Any word will do for an undef result that needs no extension.
    if (jump.arg && (jump.arg != ssa::undef || needs_extension(fn.signature.result.type, _info.module.layout)))
      place_return_value(jump.arg);
    if (_info.frame.size != 0) place(ADDSP, pep::AddrMode::I, word_immediate(_info.frame.size));
    return place(RET);
  case ssa::JumpOp::Jump: return place_jump(*jump.targets[0].block, next);
  case ssa::JumpOp::Brif: {
    const ssa::Block &if_true = *jump.targets[0].block, &if_false = *jump.targets[1].block;
    ssa::Predicate predicate = ssa::Predicate::Ne;
    ssa::ValueClass cls = ssa::ValueClass::I16;
    if (jump.has_comparison()) {
      cls = compared_class(jump.comparison);
      predicate = jump.comparison.predicate();
    } else if (const auto constant = ssa::integer_constant(fn, jump.arg)) {
      // A constant condition may exceed a word (e.g., 65536), so test all of its bits.
      return place_jump(*constant != 0 ? if_true : if_false, next);
    } else if (jump.arg.is_tmp()) cls = fn.tmps[jump.arg.index].cls;
    const ssa::Ref right = jump.has_comparison() ? jump.rhs : ssa::zero_con;
    return place_branches(select_comparison(cls, predicate, jump.arg, right, site), if_true, if_false, next);
  }
  case ssa::JumpOp::Switch: return select_switch(jump, site);
  default: unsupported(fmt::format("the jump {}", ssa::jump_info(jump.op).name));
  }
}

void InstructionSelector::select_switch(const ssa::Jump &jump, ssa::InsSite site) {
  if (ssa::is_wide(_info.fn.tmps[jump.arg.index].cls)) unsupported("a switch on a wide value");
  else if (jump.case_values.empty()) unsupported("a switch without cases");
  const auto [low, high] = std::ranges::minmax(jump.case_values | std::views::transform(case_word));
  const u32 size = high - low + 1;
  core::symbol::Entry *table = next_local_label(), *default_label = _block_labels[jump.targets[0].block->id];
  const ValueLocation entry = indexed_memory_location(label_location(table));

  // Indexing the table overwrites X. If a target reads X, save X, store the target's address in a word above the saved
  // X, pop X and RET to the target.
  if (is_register_used(register_x, site)) {
    reserve_bytes(2 * word_bytes);
    const ValueLocation saved = stack_top_location(), address = {{}, pep::AddrMode::S, word_immediate(word_bytes)};
    place(STWX, saved.mode, saved.operand);
    core::symbol::Entry *outside = next_local_label(), *chosen = next_local_label();
    place_jump_table_header(jump.arg, low, size, outside);
    place(LDWX, entry.mode, entry.operand);
    place_branch(BR, chosen);
    _streamer.append_label(outside);
    const ValueLocation fallback = label_location(default_label);
    place(LDWX, fallback.mode, fallback.operand);
    _streamer.append_label(chosen);
    place(STWX, address.mode, address.operand);
    pop(register_x);
    place(RET);
    // RET pops the word that holds the target's address.
    _pushed -= word_bytes;
  } else {
    place_jump_table_header(jump.arg, low, size, default_label);
    place(BR, entry.mode, entry.operand);
  }
  place_jump_table(jump, table, low, size);
}

void InstructionSelector::place_jump_table_header(ssa::Ref value, i16 low, u32 size, core::symbol::Entry *outside) {
  load(value, register_x);
  if (low != 0) {
    const ValueLocation lowest = immediate_location(low);
    place(SUBX, lowest.mode, lowest.operand);
  }
  place(CPWX, pep::AddrMode::I, word_immediate(size));
  // The comparison is unsigned, so BRC also takes a value below the lowest case, which wraps to a large number.
  place_branch(BRC, outside);
  place(ASLX);
}

void InstructionSelector::place_jump_table(const ssa::Jump &jump, core::symbol::Entry *table, i16 low, u32 size) {
  std::vector<core::symbol::Entry *> entries(size, _block_labels[jump.targets[0].block->id]);
  for (std::size_t i = 0; i < jump.case_values.size(); ++i)
    entries[case_word(jump.case_values[i]) - low] = _block_labels[jump.targets[i + 1].block->id];
  _streamer.append_label(table);
  for (core::symbol::Entry *entry : entries)
    _streamer.append_data(DotLiteral::Which::Byte2, label_location(entry).operand);
}

ssa::Predicate InstructionSelector::select_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left,
                                                      ssa::Ref right, ssa::InsSite site) {
  if (cls != ssa::ValueClass::I16) return select_wide_comparison(cls, predicate, left, right, site);

  // Put a slot address on the left if the other operand is in a register, since pushing the register is cheaper than
  // computing and pushing the address. Otherwise put the only operand held in a register on the left, which then needs
  // no load. With both operands in registers or neither, swap ugt and ule, since each tests Z and C while its swapped
  // predicate tests only C.
  const bool tests_z_and_c = predicate == ssa::Predicate::Ugt || predicate == ssa::Predicate::Ule;
  const ValueLocation first = location_of(left), second = location_of(right);
  bool swaps = tests_z_and_c;
  if (first.reg) swaps = second.is_slot_address || (second.reg && tests_z_and_c);
  else if (second.reg) swaps = !first.is_slot_address;
  if (swaps) {
    std::swap(left, right);
    predicate = ssa::swapped_predicate(predicate);
  }

  // CPWr only reads its register, so compare in the left operand's register even if its value stays live.
  const ScratchRegister work = register_for_value(left, site);
  // CPWr reads its right operand only as an immediate or from memory, so push a register or a slot address.
  const ValueLocation from_left = location_of(left), from_right = location_of(right);
  const bool right_pushed = from_right.reg || from_right.is_slot_address;
  if (from_right.is_slot_address) {
    load(right, work.reg);
    push(work.reg);
  } else if (from_right.reg) push(from_right.reg);
  load(left, work.reg);

  // A signed predicate, eq or ne tests only N and Z, and LDWr sets both as CPWr with 0 would.
  const bool loaded = !from_left.reg && !from_left.is_slot_address;
  if (!loaded || !is_zero(from_right) || is_unsigned(predicate)) {
    const ValueLocation from = right_pushed ? stack_top_location() : from_right;
    place(compare_row(work.reg), from.mode, from.operand);
  }
  // ADDSP keeps the flags.
  if (right_pushed) drop_word();
  return pop_after_comparison(predicate, work);
}

ssa::Predicate InstructionSelector::select_wide_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left,
                                                           ssa::Ref right, ssa::InsSite site) {
  using enum ssa::Predicate;
  // Swap the operands of ugt, ule, sgt and sle, since each tests two flags while its swapped predicate tests one.
  if (predicate == Ugt || predicate == Ule || predicate == Sgt || predicate == Sle) {
    std::swap(left, right);
    predicate = ssa::swapped_predicate(predicate);
  }

  // Scavenge before locating any word, since a push moves SP.
  const ScratchRegister work = scavenge_register(site);
  const u32 words = ssa::size_of(cls) / word_bytes;
  const auto is_zero_word = [&](u32 word) { return is_zero(word_location(right, word)); };
  const bool right_is_zero = std::ranges::all_of(std::views::iota(0u, words), is_zero_word);
  const bool is_equality = predicate == Eq || predicate == Ne;
  const bool is_signed = !is_equality && !is_unsigned(predicate);
  if (right_is_zero && is_equality) {
    // Set Z only if every word is 0.
    place_word(load_row(work.reg), left, 0);
    for (u32 word = 1; word < words; ++word) place_word(arithmetic_row(ssa::Op::Or, work.reg), left, word);
  } else if (right_is_zero && is_signed) place_word(load_row(work.reg), left, words - 1);
  else {
    // Stop at the first words that differ, from the most significant down, since they decide the result. Only the most
    // significant words have a sign, so for a signed predicate, move a lower word's borrow into N.
    core::symbol::Entry *done = next_local_label(), *lower_differs = is_signed ? next_local_label() : done;
    for (u32 word = words; word-- > 0;) {
      place_word(load_row(work.reg), left, word);
      place_word(compare_row(work.reg), right, word);
      if (word != 0) place_branch(BRNE, word + 1 == words ? done : lower_differs);
    }
    if (is_signed) {
      // C is clear after a borrow, so rotate it into bit 15 and invert it into N.
      _streamer.append_label(lower_differs);
      place(ror_row(work.reg));
      place(not_row(work.reg));
    }
    _streamer.append_label(done);
  }
  return pop_after_comparison(predicate, work);
}

ssa::Predicate InstructionSelector::pop_after_comparison(ssa::Predicate predicate, const ScratchRegister &work) {
  if (!work.pushed) return predicate;

  // Popping A overwrites N and Z but preserves C, so a predicate that tests N or Z must move to C first.
  predicate = place_flags_to_carry(predicate);
  pop(work.reg);
  return predicate;
}

ssa::Predicate InstructionSelector::place_flags_to_carry(ssa::Predicate predicate) {
  if (tests_carry(predicate)) return predicate;
  const FlagsToCarry move = flags_to_carry(predicate);
  place(MOVFLGA);
  place(ANDA, pep::AddrMode::I, word_immediate(move.mask));
  if (move.inverts_carry) {
    const u8 c = pep::uarch::csr_mask(pep::uarch::StatusPosition::C);
    place(XORA, pep::AddrMode::I, word_immediate(c));
  }
  // Sets C if A is nonzero.
  place(CPWA, pep::AddrMode::I, word_immediate(1));
  return move.predicate;
}

void InstructionSelector::place_branches(ssa::Predicate predicate, const ssa::Block &if_true,
                                         const ssa::Block &if_false, const ssa::Block *next) {
  using enum ssa::Predicate;
  // BRC, the only branch on C, is taken if C is set (i.e., on uge).
  switch (predicate) {
  case Uge: place_branch(BRC, if_true); return place_jump(if_false, next);
  case Ult: place_branch(BRC, if_false); return place_jump(if_true, next);
  case Ugt:
    place_branch(BREQ, if_false);
    place_branch(BRC, if_true);
    return place_jump(if_false, next);
  case Ule:
    place_branch(BREQ, if_true);
    place_branch(BRC, if_false);
    return place_jump(if_true, next);
  default: break;
  }
  // The inverse of each remaining predicate has a branch too, so either target can be the fall-through.
  if (&if_true == next) place_branch(branch_row(ssa::inverse_predicate(predicate).value()), if_false);
  else {
    place_branch(branch_row(predicate), if_true);
    place_jump(if_false, next);
  }
}

void InstructionSelector::place_jump(const ssa::Block &target, const ssa::Block *next) {
  if (&target != next) place_branch(BR, target);
}

void InstructionSelector::place_branch(const pep::InstructionDefinition &row, const ssa::Block &target) {
  place_branch(row, _block_labels[target.id]);
}

void InstructionSelector::place_branch(const pep::InstructionDefinition &row, core::symbol::Entry *label) {
  const ValueLocation target = label_location(label);
  place(row, target.mode, target.operand);
}

core::symbol::Entry *InstructionSelector::next_local_label() {
  if (_next_local_label == _local_labels.size()) _local_labels.push_back(_streamer.context().local_symbol());
  return _local_labels[_next_local_label++];
}

ValueLocation InstructionSelector::location_of(ssa::Ref ref) const {
  // undef may be any value, so choose 0, as the interpreter does.
  if (ref == ssa::undef) return immediate_location(0);
  else if (!ref.is_tmp()) {
    const std::optional<ssa::BaseOffset> constant = ssa::constant_base_offset(_info.fn, ref);
    if (!constant) unsupported("a constant other than an integer or an address");
    return location_of(*constant);
  }

  const ssa::TmpID tmp = ref.tmp_id();
  if (const ssa::BaseOffset *known = _info.base_offsets.find(tmp)) return location_of(*known);
  else if (const ralloc::RegisterID reg = _info.assignment.registers[tmp.value]) return {reg};
  else if (_info.labels[tmp.value]) return slot_location(tmp);
  else unsupported("a temporary with neither a register nor a slot label");
}

ValueLocation InstructionSelector::location_of(const ssa::BaseOffset &value) const {
  if (const auto *symbol = std::get_if<bts::StringID>(&value.base)) return symbol_location(*symbol, value.offset);
  else if (const auto *slot = std::get_if<ssa::TmpID>(&value.base)) {
    ValueLocation ret = slot_location(*slot, value.offset);
    ret.is_slot_address = true;
    return ret;
  } else return immediate_location(value.offset);
}

ValueLocation InstructionSelector::word_location(ssa::Ref ref, u32 word) const {
  if (ref == ssa::undef) return immediate_location(0);

  std::optional<ssa::BaseOffset> constant;
  if (!ref.is_tmp()) constant = ssa::constant_base_offset(_info.fn, ref);
  else if (const ssa::BaseOffset *known = _info.base_offsets.find(ref.tmp_id())) constant = *known;
  else if (_info.assignment.registers[ref.index])
    throw std::logic_error("InstructionSelector: a wide temporary has a register");
  else return slot_location(ref.tmp_id(), word_offset(ssa::size_of(_info.fn.tmps[ref.index].cls), word));

  if (!constant || constant->has_base()) unsupported("a wide constant other than an integer");
  return immediate_location(constant->offset >> (8 * word_bytes * word));
}

void InstructionSelector::place_word(const pep::InstructionDefinition &row, ssa::Ref ref, u32 word) {
  const ValueLocation location = word_location(ref, word);
  place(row, location.mode, location.operand);
}

ValueLocation InstructionSelector::slot_location(ssa::TmpID tmp, i64 offset) const {
  const SymbolReference reference{.target = {.symbol = _info.labels[tmp.value], .addend = _pushed + offset},
                                  .size = word_bytes};
  return {{}, pep::AddrMode::S, reference};
}

ValueLocation InstructionSelector::symbol_location(bts::StringID name, i64 offset) const {
  return {{}, pep::AddrMode::I, symbol_reference(_streamer.context(), _info.module.names.text(name), offset)};
}

InstructionSelector::ScratchRegister InstructionSelector::work_register(const ssa::Ins &ins, ssa::InsSite site) {
  if (const ralloc::RegisterID reg = _info.assignment.registers[ins.to.tmp_id().value]) return {reg};
  const std::span<const ssa::TmpID> live = _info.liveness.live_after(site);
  for (const ssa::Ref operand : ins.args) {
    if (!operand.is_tmp() || std::ranges::find(live, operand.tmp_id()) != live.end()) continue;
    else if (const ralloc::RegisterID reg = location_of(operand).reg) return {reg};
  }
  return scavenge_register(site);
}

InstructionSelector::ScratchRegister InstructionSelector::scavenge_register(ssa::InsSite site) {
  for (const ralloc::RegisterID reg : {register_a, register_x})
    if (!is_register_used(reg, site)) return {reg};
  push(register_a);
  return {.reg = register_a, .pushed = true};
}

bool InstructionSelector::is_register_used(ralloc::RegisterID reg, ssa::InsSite site) const {
  // Ignore the result, since the instruction writes it last. Callers must push an operand sharing the result's register
  // before overwriting that register.
  const ssa::Ref result = site.index < site.block->ins.size() ? site.block->ins[site.index].to : ssa::Ref{};
  const auto holds = [&](ssa::TmpID tmp) {
    return ssa::Ref::tmp(tmp) != result && _info.assignment.registers[tmp.value] == reg;
  };
  return std::ranges::any_of(_info.liveness.live_after(site), holds);
}

void InstructionSelector::load(ssa::Ref ref, ralloc::RegisterID reg) {
  const ValueLocation from = location_of(ref);
  if (from.reg) copy_register(from.reg, reg);
  else if (!from.is_slot_address) place(load_row(reg), from.mode, from.operand);
  // MOVSPA writes only A, so compute a slot address there.
  else if (reg == register_a) place_stack_address(from.operand);
  else {
    push(register_a);
    load(ref, register_a);
    copy_register(register_a, reg);
    pop(register_a);
  }
}

void InstructionSelector::load_low_byte(ssa::Ref ref, ralloc::RegisterID reg) {
  const ValueLocation from = location_of(ref);
  // A slot holds the low byte of a word at offset 1, and LDBr clears the high byte of the register.
  if (is_slot_value(from)) place(load_row(reg, 1), from.mode, with_offset(from, 1).operand);
  else {
    load(ref, reg);
    place(arithmetic_row(ssa::Op::And, reg), pep::AddrMode::I, word_immediate(bits::mask(1), Radix::Hexadecimal));
  }
}

InstructionSelector::ScratchRegister InstructionSelector::register_for_value(ssa::Ref ref, ssa::InsSite site) {
  if (const ralloc::RegisterID reg = location_of(ref).reg) return {reg};
  else return scavenge_register(site);
}

void InstructionSelector::store(ssa::Ref ref, ssa::TmpID to, ssa::InsSite site) {
  if (ref == ssa::Ref::tmp(to)) return;
  const ScratchRegister value = register_for_value(ref, site);
  load(ref, value.reg);
  store_to_slot(value.reg, to);
  if (value.pushed) pop(value.reg);
}

void InstructionSelector::store_to_slot(ralloc::RegisterID reg, ssa::TmpID tmp) {
  place(store_row(reg), pep::AddrMode::S, slot_location(tmp).operand);
}

// Copy through the stack, since no Pep/10 instruction moves one register to the other.
void InstructionSelector::copy_register(ralloc::RegisterID from, ralloc::RegisterID to) {
  if (from == to) return;
  push(from);
  pop(to);
}

void InstructionSelector::push(ralloc::RegisterID reg) {
  reserve_bytes(word_bytes);
  const ValueLocation top = stack_top_location();
  place(store_row(reg), top.mode, top.operand);
}

void InstructionSelector::pop(ralloc::RegisterID reg) {
  const ValueLocation top = stack_top_location();
  place(load_row(reg), top.mode, top.operand);
  drop_word();
}

void InstructionSelector::drop_word() { drop_bytes(word_bytes); }

void InstructionSelector::restore(ralloc::RegisterID reg, ssa::InsSite site) {
  if (is_register_used(reg, site)) pop(reg);
  else drop_word();
}

void InstructionSelector::place_stack_address(const Operand &offset) {
  place(MOVSPA);
  place(ADDA, pep::AddrMode::I, offset);
}

void InstructionSelector::reserve_bytes(u32 bytes) {
  if (bytes == 0) return;
  place(SUBSP, pep::AddrMode::I, word_immediate(bytes));
  _pushed += bytes;
}

void InstructionSelector::drop_bytes(u32 bytes) {
  if (bytes == 0) return;
  place(ADDSP, pep::AddrMode::I, word_immediate(bytes));
  _pushed -= bytes;
}

void InstructionSelector::place(const pep::InstructionDefinition &row, pep::AddrMode mode, Operand operand) {
  _streamer.append_instruction(PepInstruction{.row = &row, .mode = mode, .operand = operand});
}

} // namespace pepp::tc::backend::pep10
