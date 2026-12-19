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
#include "core/compile/backend/pep10/codegen.hpp"
#include <algorithm>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {
namespace {
constexpr const auto &ADDA = *pep::row_of(pep::pep10::instructions, "ADDA");
constexpr const auto &ADDSP = *pep::row_of(pep::pep10::instructions, "ADDSP");
constexpr const auto &ANDA = *pep::row_of(pep::pep10::instructions, "ANDA");
constexpr const auto &ASLA = *pep::row_of(pep::pep10::instructions, "ASLA");
constexpr const auto &ASRA = *pep::row_of(pep::pep10::instructions, "ASRA");
constexpr const auto &BR = *pep::row_of(pep::pep10::instructions, "BR");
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
constexpr const auto &LDWA = *pep::row_of(pep::pep10::instructions, "LDWA");
constexpr const auto &LDWX = *pep::row_of(pep::pep10::instructions, "LDWX");
constexpr const auto &MOVSPA = *pep::row_of(pep::pep10::instructions, "MOVSPA");
constexpr const auto &NEGA = *pep::row_of(pep::pep10::instructions, "NEGA");
constexpr const auto &ORA = *pep::row_of(pep::pep10::instructions, "ORA");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &STBA = *pep::row_of(pep::pep10::instructions, "STBA");
constexpr const auto &STWA = *pep::row_of(pep::pep10::instructions, "STWA");
constexpr const auto &SUBA = *pep::row_of(pep::pep10::instructions, "SUBA");
constexpr const auto &SUBSP = *pep::row_of(pep::pep10::instructions, "SUBSP");
constexpr const auto &SUBX = *pep::row_of(pep::pep10::instructions, "SUBX");
constexpr const auto &XORA = *pep::row_of(pep::pep10::instructions, "XORA");

constexpr u32 word = 2;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error("pep10 backend: " + std::string(what) + " is not supported");
}

// Returns the name with every character that a Pep/10 symbol cannot hold replaced by '_'.
std::string symbol_text(std::string_view name) {
  std::string text(name);
  for (auto &c : text)
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.')) c = '_';
  if (text.empty() || std::isdigit(static_cast<unsigned char>(text.front()))) text.insert(text.begin(), '_');
  return text;
}

// Returns a 16-bit immediate printed in signed decimal.
Operand signed_word(i64 value) {
  return Immediate{.value = static_cast<u64>(static_cast<i64>(static_cast<i16>(value))),
                   .size = word,
                   .radix = Radix::SignedDecimal};
}
// Returns a 16-bit immediate printed in decimal, for a stack offset or a byte count.
Operand unsigned_word(u32 value) {
  return Immediate{.value = value & 0xFFFF, .size = word, .radix = Radix::UnsignedDecimal};
}
Operand hex_word(u16 value) { return Immediate{.value = value, .size = word, .radix = Radix::Hexadecimal}; }
Operand symbol_operand(const core::symbol::Entry *entry, i64 addend = 0) {
  return SymbolReference{.target = {.symbol = entry, .addend = addend}, .size = word};
}

// An addressing mode and the operand it applies to.
struct Access {
  pep::AddrMode mode;
  Operand operand;
};

// Returns the row of the conditional branch that follows a comparison with the predicate.
const pep::InstructionDefinition &branch_of(ssa::Predicate predicate) {
  using P = ssa::Predicate;
  switch (predicate) {
  case P::Eq: return BREQ;
  case P::Ne: return BRNE;
  case P::Slt:
  case P::Ult: return BRLT;
  case P::Sle:
  case P::Ule: return BRLE;
  case P::Sgt:
  case P::Ugt: return BRGT;
  case P::Sge:
  case P::Uge: return BRGE;
  default: unsupported("a floating-point comparison");
  }
}

// Returns true if the predicate orders its operands as unsigned integers.
bool is_unsigned_order(ssa::Predicate predicate) {
  using P = ssa::Predicate;
  return predicate == P::Ult || predicate == P::Ule || predicate == P::Ugt || predicate == P::Uge;
}

// Lowers one function at a time. A function's frame holds, from the lowest address: scratch words for edge copies and
// comparisons, a word for each temporary other than a parameter, and the memory of each alloc.
class Lowering {
public:
  Lowering(AsmbContext &ctx, const ssa::Module &module) : _out(ctx), _ctx(ctx), _module(module) {}
  void run(const Options &options);

private:
  void startup(std::string_view entry);
  void function(const ssa::Function &fn);
  void layout();
  void block(const ssa::Block &block);
  void instruction(const ssa::Ins &ins);
  void terminate(const ssa::Jump &jump);

  void arithmetic(const pep::InstructionDefinition &row, const ssa::Ins &ins);
  void shift(const ssa::Ins &ins);
  void compare(const ssa::Ins &ins);
  void load(const ssa::Ins &ins);
  void store(const ssa::Ins &ins);
  void alloc(const ssa::Ins &ins);
  void call(const ssa::Ins &ins);
  void edge(const ssa::BlockCall &target);
  void copy_arguments(const ssa::BlockCall &target);

  // Placing lines.
  void place(const pep::InstructionDefinition &row, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});
  void place(const pep::InstructionDefinition &row, const Access &access) { place(row, access.mode, access.operand); }
  void place_branch(const pep::InstructionDefinition &row, const core::symbol::Entry *target);
  void load_a(ssa::Ref ref) { place(LDWA, read(ref)); }
  void store_a(ssa::Ref tmp) { place(STWA, pep::AddrMode::S, stack(slot(tmp))); }
  // Replaces the low byte's meaning in A with the value of an 8-bit type, so that its high byte matches.
  void extend_a(ssa::DataType type);

  // Operands.
  Operand stack(u32 offset) const { return unsigned_word(offset); }
  u32 slot(ssa::Ref tmp) const;
  Access read(ssa::Ref ref) const;
  Access pointee(ssa::Ref ref) const;
  std::optional<i64> integer_of(ssa::Ref ref) const;
  core::symbol::Entry *function_symbol(std::string_view name) const;

  Streamer<PepInstruction> _out;
  AsmbContext &_ctx;
  const ssa::Module &_module;

  // State of the function being lowered.
  const ssa::Function *_fn = nullptr;
  // Indexed by TmpID. The offset from the stack pointer at the first instruction of the body.
  std::vector<u32> _slot;
  // The offset of each alloc's memory, keyed by the index of its result.
  std::unordered_map<u32, u32> _region;
  // Indexed by Block::id.
  std::vector<core::symbol::Entry *> _labels;
  u32 _frame = 0;
  // Bytes pushed on top of the frame by a call in progress.
  u32 _pushed = 0;
};

void Lowering::run(const Options &options) {
  if (!_module.data.empty()) unsupported("a data definition");
  for (const auto &fn : _module.functions) _ctx.symbol_table()->define(symbol_text(_module.names.text(fn->name)));
  if (!options.entry.empty()) startup(options.entry);
  for (const auto &fn : _module.functions) function(*fn);
}

void Lowering::startup(std::string_view entry) {
  place(CALL, pep::AddrMode::I, symbol_operand(function_symbol(entry)));
  // The OS reserves the return-value slot above the return address.
  place(STWA, pep::AddrMode::S, stack(word));
  place(RET);
}

void Lowering::function(const ssa::Function &fn) {
  _fn = &fn;
  _pushed = 0;
  layout();
  _labels.assign(fn.blocks.size(), nullptr);
  // Nothing jumps to the start block, so it needs no label.
  for (const auto *b : fn.blocks)
    if (b->id != 0) _labels[b->id] = _ctx.local_symbol();

  _out.append_label(function_symbol(_module.names.text(fn.name)));
  if (_frame) place(SUBSP, pep::AddrMode::I, unsigned_word(_frame));
  for (const auto *b : fn.blocks) block(*b);
}

void Lowering::layout() {
  const auto &fn = *_fn;
  // Edge copies go through scratch words, because a parameter may be another edge argument.
  std::size_t scratch = 1;
  for (const auto *b : fn.blocks)
    for (const auto &target : b->jump.successors()) scratch = std::max(scratch, target.args.size());

  std::vector<bool> is_parameter(fn.tmps.size(), false);
  for (const auto id : fn.start()->params) is_parameter[id.value] = true;

  u32 offset = word * static_cast<u32>(scratch);
  _slot.assign(fn.tmps.size(), 0);
  for (std::size_t i = 1; i < fn.tmps.size(); ++i)
    if (!is_parameter[i]) _slot[i] = offset, offset += word;

  _region.clear();
  for (const auto *b : fn.blocks)
    for (const auto &ins : b->ins) {
      if (ins.op.op != ssa::Op::Alloc) continue;
      const auto size = integer_of(ins.args[0]);
      if (!size || *size < 0) unsupported("an alloc of unknown size");
      _region[ins.to.index] = offset;
      offset += (static_cast<u32>(*size) + 1) & ~u32{1};
    }
  if (offset > 0x7FFF) unsupported("a frame larger than 32 KiB");
  _frame = offset;

  // Parameters sit above the frame and the return address.
  u32 position = _frame + word;
  for (const auto id : fn.start()->params) _slot[id.value] = position, position += word;
}

void Lowering::block(const ssa::Block &block) {
  if (block.id != 0) _out.append_label(_labels[block.id]);
  for (const auto &ins : block.ins) instruction(ins);
  terminate(block.jump);
}

void Lowering::instruction(const ssa::Ins &ins) {
  using ssa::Op;
  if (ins.to && ins.cls != ssa::ValueClass::I16) unsupported("a value wider than 16 bits");
  switch (ins.op.op) {
  case Op::Nop: break;
  case Op::Copy:
    load_a(ins.args[0]);
    store_a(ins.to);
    break;
  case Op::Neg:
    load_a(ins.args[0]);
    place(NEGA);
    store_a(ins.to);
    break;
  case Op::Add: arithmetic(ADDA, ins); break;
  case Op::Sub: arithmetic(SUBA, ins); break;
  case Op::And: arithmetic(ANDA, ins); break;
  case Op::Or: arithmetic(ORA, ins); break;
  case Op::Xor: arithmetic(XORA, ins); break;
  case Op::Shl:
  case Op::Sar:
  case Op::Shr: shift(ins); break;
  case Op::Cmp: compare(ins); break;
  case Op::Load: load(ins); break;
  case Op::Store: store(ins); break;
  case Op::Ext:
    load_a(ins.args[0]);
    extend_a(ins.op.type());
    store_a(ins.to);
    break;
  case Op::Alloc: alloc(ins); break;
  case Op::Call: call(ins); break;
  default: unsupported("the operation " + std::string(ssa::op_info(ins.op.op).name));
  }
}

void Lowering::terminate(const ssa::Jump &jump) {
  using ssa::JumpOp;
  switch (jump.op) {
  case JumpOp::Ret:
    if (jump.arg) load_a(jump.arg);
    if (_frame) place(ADDSP, pep::AddrMode::I, unsigned_word(_frame));
    place(RET);
    break;
  case JumpOp::Jump: edge(jump.targets[0]); break;
  case JumpOp::Brif: {
    auto *otherwise = _ctx.local_symbol();
    load_a(jump.arg);
    place_branch(BREQ, otherwise);
    edge(jump.targets[0]);
    _out.append_label(otherwise);
    edge(jump.targets[1]);
    break;
  }
  case JumpOp::Switch: {
    // Each case branches to a stub that copies its edge's arguments, since the copies would clobber A.
    std::vector<core::symbol::Entry *> stubs;
    load_a(jump.arg);
    for (const auto value : jump.case_values) {
      stubs.push_back(_ctx.local_symbol());
      place(CPWA, pep::AddrMode::I, signed_word(value));
      place_branch(BREQ, stubs.back());
    }
    edge(jump.targets[0]);
    for (std::size_t i = 0; i < stubs.size(); ++i) {
      _out.append_label(stubs[i]);
      edge(jump.targets[i + 1]);
    }
    break;
  }
  case JumpOp::Trap: {
    auto *spin = _ctx.local_symbol();
    _out.append_label(spin);
    place_branch(BR, spin);
    break;
  }
  case JumpOp::None: throw std::logic_error("pep10 backend: a block has no jump");
  }
}

void Lowering::arithmetic(const pep::InstructionDefinition &row, const ssa::Ins &ins) {
  load_a(ins.args[0]);
  place(row, read(ins.args[1]));
  store_a(ins.to);
}

void Lowering::shift(const ssa::Ins &ins) {
  const auto op = ins.op.op;
  // Pep/10 shifts one bit at a time, and ASRA is the only right shift, so a logical shift clears the sign afterward.
  const auto step = [&] {
    place(op == ssa::Op::Shl ? ASLA : ASRA);
    if (op == ssa::Op::Shr) place(ANDA, pep::AddrMode::I, hex_word(0x7FFF));
  };
  load_a(ins.args[0]);
  if (const auto count = integer_of(ins.args[1])) {
    for (i64 i = 0; i < std::min<i64>(*count, 16); ++i) step();
  } else {
    auto *top = _ctx.local_symbol();
    auto *done = _ctx.local_symbol();
    place(LDWX, read(ins.args[1]));
    _out.append_label(top);
    place(CPWX, pep::AddrMode::I, signed_word(0));
    place_branch(BRLE, done);
    step();
    place(SUBX, pep::AddrMode::I, signed_word(1));
    place_branch(BR, top);
    _out.append_label(done);
  }
  store_a(ins.to);
}

void Lowering::compare(const ssa::Ins &ins) {
  const auto predicate = ins.op.predicate();
  const auto type = ins.op.type();
  const auto &branch = branch_of(predicate);
  const auto [a, b] = ins.args;
  // CPWA compares as signed, so an unsigned order flips both sign bits first. Both operands need the scratch word
  // when either one must be adjusted.
  const bool flip = is_unsigned_order(predicate);
  if (flip || type.bits == 8) {
    load_a(b);
    extend_a(type);
    if (flip) place(XORA, pep::AddrMode::I, hex_word(0x8000));
    place(STWA, pep::AddrMode::S, stack(0));
    load_a(a);
    extend_a(type);
    if (flip) place(XORA, pep::AddrMode::I, hex_word(0x8000));
    place(CPWA, pep::AddrMode::S, stack(0));
  } else {
    load_a(a);
    place(CPWA, read(b));
  }

  auto *yes = _ctx.local_symbol();
  auto *done = _ctx.local_symbol();
  place_branch(branch, yes);
  place(LDWA, pep::AddrMode::I, signed_word(0));
  place_branch(BR, done);
  _out.append_label(yes);
  place(LDWA, pep::AddrMode::I, signed_word(1));
  _out.append_label(done);
  store_a(ins.to);
}

void Lowering::load(const ssa::Ins &ins) {
  const auto type = ins.op.type();
  const bool byte = type.bits == 8;
  if (!(byte || type.bits == 0 || type.bits == 16) || type.encoding == ssa::Encoding::Float)
    unsupported("a load of this type");
  place(byte ? LDBA : LDWA, pointee(ins.args[0]));
  if (byte && type.encoding == ssa::Encoding::Signed) extend_a(type);
  store_a(ins.to);
}

void Lowering::store(const ssa::Ins &ins) {
  const auto type = ins.op.type();
  const bool byte = type.bits == 8;
  if (!(byte || type.bits == 0 || type.bits == 16) || type.encoding == ssa::Encoding::Float)
    unsupported("a store of this type");
  load_a(ins.args[0]);
  place(byte ? STBA : STWA, pointee(ins.args[1]));
}

void Lowering::alloc(const ssa::Ins &ins) {
  place(MOVSPA);
  place(ADDA, pep::AddrMode::I, unsigned_word(_region.at(ins.to.index) + _pushed));
  store_a(ins.to);
}

void Lowering::call(const ssa::Ins &ins) {
  const auto &site = _fn->calls[ins.args[1].index];
  if (site.signature.result.aggregate) unsupported("an aggregate result");
  for (const auto &param : site.signature.params)
    if (param.purpose != ssa::ArgumentPurpose::Normal || param.aggregate) unsupported("an aggregate argument");

  const u32 bytes = word * static_cast<u32>(site.args.size());
  if (bytes) place(SUBSP, pep::AddrMode::I, unsigned_word(bytes)), _pushed += bytes;
  // The first argument sits at the new stack pointer.
  for (std::size_t i = 0; i < site.args.size(); ++i) {
    load_a(site.args[i]);
    place(STWA, pep::AddrMode::S, stack(word * static_cast<u32>(i)));
  }

  const auto callee = ins.args[0];
  if (callee.is_tmp()) {
    place(LDWX, read(callee));
    place(CALL, pep::AddrMode::X, unsigned_word(0));
  } else place(CALL, pep::AddrMode::I, read(callee).operand);
  if (bytes) place(ADDSP, pep::AddrMode::I, unsigned_word(bytes)), _pushed -= bytes;
  if (ins.to) store_a(ins.to);
}

void Lowering::edge(const ssa::BlockCall &target) {
  copy_arguments(target);
  place_branch(BR, _labels[target.block->id]);
}

void Lowering::copy_arguments(const ssa::BlockCall &target) {
  const auto &params = target.block->params;
  if (params.size() == 1) {
    load_a(target.args[0]);
    store_a(ssa::Ref::tmp(params[0]));
    return;
  }
  for (std::size_t i = 0; i < params.size(); ++i) {
    load_a(target.args[i]);
    place(STWA, pep::AddrMode::S, stack(word * static_cast<u32>(i)));
  }
  for (std::size_t i = 0; i < params.size(); ++i) {
    place(LDWA, pep::AddrMode::S, stack(word * static_cast<u32>(i)));
    store_a(ssa::Ref::tmp(params[i]));
  }
}

void Lowering::place(const pep::InstructionDefinition &row, pep::AddrMode mode, Operand operand) {
  _out.append_instruction(PepInstruction{.row = &row, .mode = mode, .operand = operand});
}

void Lowering::place_branch(const pep::InstructionDefinition &row, const core::symbol::Entry *target) {
  place(row, pep::AddrMode::I, symbol_operand(target));
}

void Lowering::extend_a(ssa::DataType type) {
  if (type.encoding == ssa::Encoding::Float) unsupported("a floating-point extension");
  if (type.bits == 16) return;
  else if (type.bits != 8) unsupported("an extension from this width");
  place(ANDA, pep::AddrMode::I, hex_word(0x00FF));
  if (type.encoding != ssa::Encoding::Signed) return;
  // Flipping the sign bit and subtracting it back moves bit 7 into the high byte.
  place(XORA, pep::AddrMode::I, hex_word(0x0080));
  place(SUBA, pep::AddrMode::I, hex_word(0x0080));
}

u32 Lowering::slot(ssa::Ref tmp) const {
  if (_fn->tmps[tmp.index].cls != ssa::ValueClass::I16) unsupported("a value wider than 16 bits");
  return _slot[tmp.index] + _pushed;
}

Access Lowering::read(ssa::Ref ref) const {
  if (ref.kind == ssa::RefKind::Tmp) return {pep::AddrMode::S, stack(slot(ref))};
  if (ref.kind != ssa::RefKind::Con) throw std::logic_error("pep10 backend: a call site is not a value");
  const auto &value = _fn->cons[ref.index].value;
  if (const auto *number = std::get_if<i64>(&value)) return {pep::AddrMode::I, signed_word(*number)};
  else if (std::holds_alternative<ssa::Undefined>(value)) return {pep::AddrMode::I, signed_word(0)};
  else if (const auto *address = std::get_if<ssa::SymbolAddress>(&value))
    return {pep::AddrMode::I, symbol_operand(function_symbol(_module.names.text(address->symbol)), address->offset)};
  unsupported("a floating-point constant");
}

Access Lowering::pointee(ssa::Ref ref) const {
  auto access = read(ref);
  access.mode = access.mode == pep::AddrMode::S ? pep::AddrMode::SF : pep::AddrMode::D;
  return access;
}

std::optional<i64> Lowering::integer_of(ssa::Ref ref) const {
  if (ref.kind != ssa::RefKind::Con) return std::nullopt;
  if (const auto *number = std::get_if<i64>(&_fn->cons[ref.index].value)) return *number;
  return std::nullopt;
}

core::symbol::Entry *Lowering::function_symbol(std::string_view name) const {
  return _ctx.symbol_table()->reference(symbol_text(name)).get();
}
} // namespace

void lower(AsmbContext &ctx, const ssa::Module &module, const Options &options) {
  Lowering(ctx, module).run(options);
}

} // namespace pepp::tc::backend::pep10
