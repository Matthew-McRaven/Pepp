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
#include <fmt/format.h>
#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/strings.hpp"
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
constexpr const auto &BRC = *pep::row_of(pep::pep10::instructions, "BRC");
constexpr const auto &BREQ = *pep::row_of(pep::pep10::instructions, "BREQ");
constexpr const auto &BRGE = *pep::row_of(pep::pep10::instructions, "BRGE");
constexpr const auto &BRGT = *pep::row_of(pep::pep10::instructions, "BRGT");
constexpr const auto &BRLE = *pep::row_of(pep::pep10::instructions, "BRLE");
constexpr const auto &BRLT = *pep::row_of(pep::pep10::instructions, "BRLT");
constexpr const auto &BRNE = *pep::row_of(pep::pep10::instructions, "BRNE");
constexpr const auto &CALL = *pep::row_of(pep::pep10::instructions, "CALL");
constexpr const auto &CPWA = *pep::row_of(pep::pep10::instructions, "CPWA");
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
constexpr const auto &XORA = *pep::row_of(pep::pep10::instructions, "XORA");

constexpr u32 word = 2;

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error("pep10 backend: " + std::string(what) + " is not supported");
}

// Returns the name with each character outside [A-Za-z0-9_] replaced by "_X" and two hex digits (e.g., ".str" becomes
// "_X2estr"), prefixed with '_' if empty or starting with a digit. C reserves "_X" for the implementation, so a user's
// name cannot collide with a replaced character.
std::string symbol_text(std::string_view name) {
  std::string text;
  for (const char c : name) {
    if (bits::is_ascii_ident(c)) text.push_back(c);
    else text += fmt::format("_X{:02x}", static_cast<unsigned char>(c));
  }
  if (text.empty() || bits::is_ascii_digit(text.front())) text.insert(text.begin(), '_');
  return text;
}

Operand signed_word(i64 value) {
  return Immediate{.value = static_cast<u64>(static_cast<i64>(static_cast<i16>(value))),
                   .size = word,
                   .radix = Radix::SignedDecimal};
}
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

// Returns true if the type is an untyped whole word (0 bits) or a non-float integer of 8 or 16 bits.
bool is_byte_or_word(ssa::DataType type) {
  return (type.bits == 8 || type.bits == 0 || type.bits == 16) && type.encoding != ssa::Encoding::Float;
}

// Returns the conditional branch taken when a comparison with the predicate holds. Throws for an unsigned order, which
// compare tests with BRC.
const pep::InstructionDefinition &branch_of(ssa::Predicate predicate) {
  using P = ssa::Predicate;
  switch (predicate) {
  case P::Eq: return BREQ;
  case P::Ne: return BRNE;
  case P::Slt: return BRLT;
  case P::Sle: return BRLE;
  case P::Sgt: return BRGT;
  case P::Sge: return BRGE;
  default: unsupported("a comparison of this kind");
  }
}

// Returns true if the predicate orders its operands as unsigned integers.
bool is_unsigned_order(ssa::Predicate predicate) {
  using P = ssa::Predicate;
  return predicate == P::Ult || predicate == P::Ule || predicate == P::Ugt || predicate == P::Uge;
}

// The lowering of a module, one function at a time. A frame holds scratch words for block-argument copies and
// comparisons at the lowest addresses, then a word for each temporary other than a parameter, then the memory of each
// alloc.
class Lowering {
public:
  Lowering(AsmbContext &ctx, const ssa::Module &module) : _out(ctx), _ctx(ctx), _module(module) {}
  void run(const Options &options);

private:
  void startup(std::string_view entry);
  // Places the label of a function or data definition, and exports it unless its linkage is internal.
  void define_label(core::symbol::Entry *symbol, ssa::Linkage linkage);
  void data(const ssa::DataDefinition &definition);
  void data_value(const ssa::DataValue &item);
  void data_integer(u64 value, u8 size);
  void function(const ssa::Function &fn);
  void layout();
  // Throws if a result or parameter of the signature is not a 16-bit integer.
  void require_words(const ssa::Signature &signature) const;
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
  // Copies the arguments of a block call into the parameters of the callee, then branches to it.
  void jump_to(const ssa::BlockCall &target);
  void copy_arguments(const ssa::BlockCall &target);

  void place(const pep::InstructionDefinition &row, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});
  void place(const pep::InstructionDefinition &row, const Access &access) { place(row, access.mode, access.operand); }
  void place_branch(const pep::InstructionDefinition &row, const core::symbol::Entry *target);
  void load_a(ssa::Ref ref) { place(LDWA, read(ref)); }
  void store_a(ssa::Ref tmp) { place(STWA, pep::AddrMode::S, stack(slot(tmp))); }
  // Extends the 8-bit value in the low byte of A to 16 bits, by sign for a signed type and by zeros otherwise.
  void extend_a(ssa::DataType type);

  Operand stack(u32 offset) const { return unsigned_word(offset); }
  u32 slot(ssa::Ref tmp) const;
  Access read(ssa::Ref ref) const;
  Access pointee(ssa::Ref ref) const;
  std::optional<i64> integer_of(ssa::Ref ref) const;
  core::symbol::Entry *symbol_for(std::string_view name) const;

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
  // A function may use a later function or data item, so define every symbol first.
  for (const auto &fn : _module.functions) _ctx.symbol_table()->define(symbol_text(_module.names.text(fn->name)));
  for (const auto &definition : _module.data)
    _ctx.symbol_table()->define(symbol_text(_module.names.text(definition.name)));
  if (!options.entry.empty()) startup(options.entry);
  for (const auto &fn : _module.functions) function(*fn);
  for (const auto &definition : _module.data) data(definition);
}

void Lowering::data(const ssa::DataDefinition &definition) {
  if (definition.duration != ssa::StorageDuration::Static) unsupported("thread-local storage");
  define_label(symbol_for(_module.names.text(definition.name)), definition.linkage);
  for (const auto &item : definition.items) {
    if (const auto *value = std::get_if<ssa::DataValue>(&item)) data_value(*value);
    else if (const auto *zeros = std::get_if<ssa::DataZeros>(&item)) {
      if (zeros->count > 0xFFFF) unsupported("a run of zeros longer than 64 KiB");
      if (zeros->count) _out.allocate_line<DotBlock>(Argument{unsigned_word(static_cast<u32>(zeros->count))});
    } else if (const auto *string = std::get_if<ssa::DataString>(&item)) {
      const auto bytes = _ctx.arena().copy_text(_module.names.text(string->bytes));
      _out.append_data(DotLiteral::Which::ASCII, String{bytes});
    }
  }
}

void Lowering::data_value(const ssa::DataValue &item) {
  const u8 size = item.type.bits / 8;
  if (const auto *address = std::get_if<ssa::SymbolAddress>(&item.value.value)) {
    if (size != word) unsupported("a symbol address that is not 16 bits");
    const auto *symbol = symbol_for(_module.names.text(address->symbol));
    _out.append_data(DotLiteral::Which::Byte2, symbol_operand(symbol, address->offset));
  } else if (const auto *number = std::get_if<i64>(&item.value.value)) data_integer(static_cast<u64>(*number), size);
  else if (std::holds_alternative<ssa::Undefined>(item.value.value)) data_integer(0, size);
  else if (const auto bits = ssa::float_bits(item.value)) data_integer(*bits, size);
  else unsupported("this data constant");
}

// Places a big-endian integer of 1, 2, 4 or 8 bytes as a byte or as words, high word first.
void Lowering::data_integer(u64 value, u8 size) {
  if (size == 1) _out.append_data(DotLiteral::Which::Byte1, Immediate{.value = value & 0xFF, .size = 1});
  else if (size != 2 && size != 4 && size != 8) unsupported("a data item of this size");
  else
    for (int shift = 8 * size - 16; shift >= 0; shift -= 16)
      _out.append_data(DotLiteral::Which::Byte2, unsigned_word(static_cast<u32>((value >> shift) & 0xFFFF)));
}

void Lowering::define_label(core::symbol::Entry *symbol, ssa::Linkage linkage) {
  if (linkage != ssa::Linkage::Internal) {
    symbol->binding = core::symbol::Binding::Global;
    _out.allocate_line<DotAnnotate>(DotAnnotate::Which::EXPORT, Argument{symbol_operand(symbol)});
  }
  _out.append_label(symbol);
}

void Lowering::startup(std::string_view entry) {
  place(CALL, pep::AddrMode::I, symbol_operand(symbol_for(entry)));
  // The OS reserves the return-value slot above the return address.
  place(STWA, pep::AddrMode::S, stack(word));
  place(RET);
}

void Lowering::function(const ssa::Function &fn) {
  _fn = &fn;
  _pushed = 0;
  require_words(fn.signature);
  layout();
  _labels.assign(fn.blocks.size(), nullptr);
  // Nothing jumps to the start block, so it needs no label.
  for (const auto *b : fn.blocks)
    if (b->id != 0) _labels[b->id] = _ctx.local_symbol();

  define_label(symbol_for(_module.names.text(fn.name)), fn.linkage);
  if (_frame) place(SUBSP, pep::AddrMode::I, unsigned_word(_frame));
  for (const auto *b : fn.blocks) block(*b);
}

void Lowering::require_words(const ssa::Signature &signature) const {
  const auto is_word = [&](const ssa::AbiParam &param) {
    const auto cls = ssa::promoted_class(param.type, _module.layout);
    return !cls || *cls == ssa::ValueClass::I16;
  };
  if (!is_word(signature.result) || !std::ranges::all_of(signature.params, is_word))
    unsupported("a parameter or result that is not 16 bits");
}

void Lowering::layout() {
  const auto &fn = *_fn;
  // A pass leaves the temporaries it replaced unused, so check only block parameters. Instructions check the rest.
  for (const auto *b : fn.blocks)
    for (const auto id : b->params)
      if (fn.tmps[id.value].cls != ssa::ValueClass::I16) unsupported("a value wider than 16 bits");
  // Block-argument copies go through scratch words, because a parameter may be another block call's argument.
  std::size_t scratch = 1;
  for (const auto *b : fn.blocks)
    for (const auto &target : b->jump.successors()) scratch = std::max(scratch, target.args.size());

  std::vector<bool> is_parameter(fn.tmps.size(), false);
  for (const auto id : fn.start()->params) is_parameter[id.value] = true;

  u32 offset = word * static_cast<u32>(scratch);
  _slot.assign(fn.tmps.size(), 0);
  for (std::size_t i = 1; i < fn.tmps.size(); ++i)
    if (!is_parameter[i]) {
      _slot[i] = offset;
      offset += word;
    }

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
  case JumpOp::Jump: jump_to(jump.targets[0]); break;
  case JumpOp::Brif: {
    auto *otherwise = _ctx.local_symbol();
    load_a(jump.arg);
    place_branch(BREQ, otherwise);
    jump_to(jump.targets[0]);
    _out.append_label(otherwise);
    jump_to(jump.targets[1]);
    break;
  }
  case JumpOp::Switch: {
    // Copying a case's block arguments clobbers A, so each case branches to a label that copies them.
    std::vector<core::symbol::Entry *> case_labels;
    load_a(jump.arg);
    for (const auto value : jump.case_values) {
      case_labels.push_back(_ctx.local_symbol());
      place(CPWA, pep::AddrMode::I, signed_word(value));
      place_branch(BREQ, case_labels.back());
    }
    jump_to(jump.targets[0]);
    for (std::size_t i = 0; i < case_labels.size(); ++i) {
      _out.append_label(case_labels[i]);
      jump_to(jump.targets[i + 1]);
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
  // A shift by a variable is a call to compiler-rt (ssa::expand_libcalls).
  const auto count = integer_of(ins.args[1]);
  if (!count) unsupported("a shift by a variable");
  load_a(ins.args[0]);
  for (i64 i = 0; i < std::min<i64>(*count, 16); ++i) step();
  store_a(ins.to);
}

void Lowering::compare(const ssa::Ins &ins) {
  using P = ssa::Predicate;
  const auto predicate = ins.op.predicate();
  const auto type = ins.op.type();
  // An unsigned order tests C, which CPWA sets if A >= operand. Ugt and Ule swap the operands to reuse Ult and Uge.
  const bool unsigned_order = is_unsigned_order(predicate);
  const bool swap = predicate == P::Ugt || predicate == P::Ule;
  const auto [a, b] = swap ? std::array{ins.args[1], ins.args[0]} : ins.args;
  if (type.bits == 8) {
    // Extending an operand needs A, so the second operand waits in the scratch word.
    load_a(b);
    extend_a(type);
    place(STWA, pep::AddrMode::S, stack(0));
    load_a(a);
    extend_a(type);
    place(CPWA, pep::AddrMode::S, stack(0));
  } else {
    load_a(a);
    place(CPWA, read(b));
  }

  // The branch jumps to the load of the taken value, and the fallthrough loads the other.
  const bool carry_is_true = predicate == P::Uge || predicate == P::Ule;
  const auto &branch = unsigned_order ? BRC : branch_of(predicate);
  const i64 taken = unsigned_order ? carry_is_true : 1;
  auto *target = _ctx.local_symbol();
  auto *done = _ctx.local_symbol();
  place_branch(branch, target);
  place(LDWA, pep::AddrMode::I, signed_word(1 - taken));
  place_branch(BR, done);
  _out.append_label(target);
  place(LDWA, pep::AddrMode::I, signed_word(taken));
  _out.append_label(done);
  store_a(ins.to);
}

void Lowering::load(const ssa::Ins &ins) {
  const auto type = ins.op.type();
  const bool byte = type.bits == 8;
  if (!is_byte_or_word(type)) unsupported("a load of this type");
  place(byte ? LDBA : LDWA, pointee(ins.args[0]));
  if (byte && type.encoding == ssa::Encoding::Signed) extend_a(type);
  store_a(ins.to);
}

void Lowering::store(const ssa::Ins &ins) {
  const auto type = ins.op.type();
  const bool byte = type.bits == 8;
  if (!is_byte_or_word(type)) unsupported("a store of this type");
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
  require_words(site.signature);
  if (site.signature.result.aggregate) unsupported("an aggregate result");
  for (const auto &param : site.signature.params)
    if (param.purpose != ssa::ArgumentPurpose::Normal || param.aggregate)
      unsupported("a special or aggregate argument");

  const u32 bytes = word * static_cast<u32>(site.args.size());
  if (bytes) {
    place(SUBSP, pep::AddrMode::I, unsigned_word(bytes));
    _pushed += bytes;
  }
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
  if (bytes) {
    place(ADDSP, pep::AddrMode::I, unsigned_word(bytes));
    _pushed -= bytes;
  }
  if (ins.to) store_a(ins.to);
}

void Lowering::jump_to(const ssa::BlockCall &target) {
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
    return {pep::AddrMode::I, symbol_operand(symbol_for(_module.names.text(address->symbol)), address->offset)};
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

core::symbol::Entry *Lowering::symbol_for(std::string_view name) const {
  return _ctx.symbol_table()->reference(symbol_text(name)).get();
}
} // namespace

void lower(AsmbContext &ctx, const ssa::Module &module, const Options &options) {
  Lowering(ctx, module).run(options);
}

} // namespace pepp::tc::backend::pep10
