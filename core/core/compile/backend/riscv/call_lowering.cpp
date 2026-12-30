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
#include "core/compile/backend/riscv/call_lowering.hpp"
#include <algorithm>
#include <bit>
#include <utility>
#include <vector>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;

// A blit needing more stores calls memcpy.
constexpr u32 max_stores_per_blit = 8;

class CallLowering {
public:
  CallLowering(Function &fn, Module &module)
      : _fn(fn), _module(module), _builder(fn), _locations(locate_arguments(fn.signature, module)) {}

  void run() {
    lower_formal_arguments();
    rewrite_instructions(_fn, _builder, [&](const Ins &ins) {
      if (ins.op.opcode == Opcode::Call) lower_call(ins);
      else if (ins.op.opcode == Opcode::Blit)
        append_blit({ins.op.size(), ins.op.alignment()}, ins.args[0], ins.args[1]);
      else if (ins.op.opcode == Opcode::Vastart)
        _builder.append_store(word, append(Opcode::Copy, {_unnamed_arguments}), ins.args[0]);
      else _builder.append_instruction(ins);
    });
    for (Block *block : _fn.blocks) {
      _builder.switch_to_block(block);
      if (block->terminator.op == TerminatorOp::Ret) lower_return(block->terminator);
    }
    std::vector<Ins> &entry = _fn.entry()->ins;
    entry.insert(entry.begin(), _allocs.begin(), _allocs.end());
  }

private:
  Ref append(Operation op, std::array<Ref, 2> args) { return _builder.append_instruction(op, ValueClass::I32, args); }
  Ref address_at(Ref base, i64 offset) { return _builder.append_offset_address(ValueClass::I32, base, offset); }

  // Returns the address of a new stack slot, in the given temporary if not null.
  Ref create_slot(const ObjectLayout &layout, Ref address = {}) {
    Ins alloc = _builder.new_alloc(ValueClass::I32, layout.size, layout.align);
    if (address) alloc.to = address;
    return _allocs.emplace_back(alloc).to;
  }
  // Returns the layout of a slot loaded or stored a word at a time.
  static ObjectLayout whole_words(const ObjectLayout &layout) {
    return {bits::align_up(layout.size, word_bytes), std::max<u32>(layout.align, word_bytes)};
  }

  // Reads all incoming registers before other instructions can overwrite them.
  void lower_formal_arguments() {
    Block &entry = *_fn.entry();
    std::vector<Ins> body = std::exchange(entry.ins, {});
    const std::vector<TmpID> params = std::exchange(entry.params, {});
    _builder.switch_to_block(&entry);
    if (_locations.result.is_indirect) _result_address = append(Opcode::Copy, {register_ref(ABIReg::a0)});
    std::vector<std::vector<Ref>> values;
    for (const ArgumentLocation &location : _locations.arguments) {
      values.emplace_back();
      for (const WordLocation &at : location.words) values.back().push_back(read_word(at));
    }
    if (_fn.signature.variadic) save_unnamed_arguments();
    for (std::size_t i = 0; i < params.size(); ++i)
      define_from_words(Ref::tmp(params[i]), _fn.signature.params[i], _locations.arguments[i], values[i]);
    entry.ins.insert(entry.ins.end(), body.begin(), body.end());
  }

  Ref read_word(const WordLocation &at) {
    if (at.reg) return append(Opcode::Copy, {at.reg});
    const auto offset = static_cast<i32>(at.stack_offset);
    return append(Opcode::Load,
                  {_fn.new_stack_slot({.size = word_bytes, .alignment = word_bytes, .entry_offset = offset})});
  }

  // Stores the unnamed argument registers below the caller's stack arguments, making one array for vastart.
  void save_unnamed_arguments() {
    const u32 used = _locations.register_count;
    const u32 bytes = word_bytes * (argument_registers.size() - used);
    const i32 offset = bytes ? -static_cast<i32>(bytes) : static_cast<i32>(_locations.stack_bytes);
    _unnamed_arguments = _fn.new_stack_slot({.size = bytes, .alignment = word_bytes, .entry_offset = offset});
    std::vector<Ref> values;
    for (std::size_t i = used; i < argument_registers.size(); ++i)
      values.push_back(append(Opcode::Copy, {register_ref(argument_registers[i])}));
    for (std::size_t i = 0; i < values.size(); ++i)
      _builder.append_store(word, values[i],
                            _fn.new_memory_operand(_unnamed_arguments, static_cast<i64>(word_bytes * i)));
  }

  // Defines a parameter or call result from its words. A record's temporary holds its address.
  void define_from_words(Ref to, const AbiParam &type, const ArgumentLocation &location, std::span<const Ref> words) {
    if (type.aggregate && !location.is_indirect) {
      create_slot(whole_words(argument_layout(type, _module)), to);
      for (std::size_t i = 0; i < words.size(); ++i)
        _builder.append_store(word, words[i], address_at(to, static_cast<i64>(word_bytes * i)));
    } else if (words.size() == 1) _builder.append_instruction({Opcode::Copy, ValueClass::I32, to, {words[0]}});
    else {
      const Operation extend{Opcode::Ext, {Encoding::Unsigned, 32}};
      const Ref low = _builder.append_instruction(extend, ValueClass::I64, {words[0]});
      const Ref high = _builder.append_instruction(extend, ValueClass::I64, {words[1]});
      const Ref shifted = _builder.append_instruction(Opcode::Shl, ValueClass::I64, {high, _fn.get_con({i64{32}})});
      _builder.append_instruction({Opcode::Or, ValueClass::I64, to, {low, shifted}});
    }
  }

  // Returns the words to pass. The callee may write a record passed by reference, so pass a copy.
  std::vector<Ref> split_into_words(Ref value, const AbiParam &type, const ArgumentLocation &location) {
    const ObjectLayout layout = argument_layout(type, _module);
    if (location.is_indirect) {
      const Ref copy = create_slot(layout);
      append_blit(layout, value, copy);
      return {copy};
    } else if (type.aggregate) {
      const Ref address = in_whole_words(value, layout);
      std::vector<Ref> ret;
      for (std::size_t i = 0; i < location.words.size(); ++i)
        ret.push_back(append(Opcode::Load, {address_at(address, static_cast<i64>(word_bytes * i))}));
      return ret;
    } else if (location.words.size() == 1) return {value};
    const Ref high = _builder.append_instruction(Opcode::Shr, ValueClass::I64, {value, _fn.get_con({i64{32}})});
    return {append({Opcode::Trunc, double_word}, {value}), append({Opcode::Trunc, double_word}, {high})};
  }

  // Returns the address of the record, or of a copy if a load of its words would be misaligned or pass its end.
  Ref in_whole_words(Ref address, const ObjectLayout &layout) {
    if (layout.align >= word_bytes || layout.size == 0) return address;
    const Ref copy = create_slot(whole_words(layout));
    append_blit(layout, address, copy);
    return copy;
  }

  void lower_call(const Ins &call) {
    const CallSite site = call_site(_fn, call);
    const ArgumentLocations locations = locate_arguments(site.signature, _module);
    std::vector<std::pair<WordLocation, Ref>> words;
    const Ref result = call.to;
    if (locations.result.is_indirect) {
      const Ref slot = create_slot(argument_layout(site.signature.result, _module), result);
      words.emplace_back(locations.result.words[0], slot);
    }
    // Copying a record may call memcpy, so read every argument before writing the first register.
    for (std::size_t i = 0; i < site.args.size(); ++i) {
      const std::vector<Ref> values = split_into_words(site.args[i], site.signature.params[i], locations.arguments[i]);
      for (std::size_t j = 0; j < values.size(); ++j) words.emplace_back(locations.arguments[i].words[j], values[j]);
    }
    append_call(call.args[0], words, locations.result.is_indirect ? AbiParam{} : site.signature.result);
    if (!result || locations.result.is_indirect) return;
    std::vector<Ref> values;
    for (const WordLocation &at : locations.result.words) values.push_back(read_word(at));
    define_from_words(result, site.signature.result, locations.result, values);
  }

  void append_call(Ref callee, std::span<const std::pair<WordLocation, Ref>> words, const AbiParam &result) {
    for (const auto &[at, value] : words)
      if (!at.reg)
        _builder.append_store(word, value, _fn.new_memory_operand(register_ref(ABIReg::sp), at.stack_offset));
    std::vector<Ref> registers;
    for (const auto &[at, value] : words)
      if (at.reg) {
        _builder.append_instruction({Opcode::Copy, ValueClass::I32, at.reg, {value}});
        registers.push_back(at.reg);
      }
    std::vector<AbiParam> params(registers.size(), AbiParam{word});
    const Ref site = _fn.new_call_site({registers, {params, result}});
    _builder.append_instruction({Opcode::Call, ValueClass::None, {}, {callee, site}});
  }

  void append_blit(const ObjectLayout &layout, Ref source, Ref destination) {
    const u32 widest = std::min<u32>(layout.align, word_bytes);
    const u64 stores = layout.size / widest + std::popcount(layout.size % widest);
    if (stores > max_stores_per_blit) return append_memcpy(layout.size, source, destination);
    for (u64 done = 0; done < layout.size;) {
      const u64 width = std::min<u64>(widest, std::bit_floor(layout.size - done));
      const auto bits = static_cast<u8>(8 * width);
      const Operation load =
          width == word_bytes ? Operation{Opcode::Load} : Operation{Opcode::Load, DataType{Encoding::Unsigned, bits}};
      const Ref value = append(load, {address_at(source, static_cast<i64>(done))});
      _builder.append_store({Encoding::Bits, bits}, value, address_at(destination, static_cast<i64>(done)));
      done += width;
    }
  }

  // A freestanding program must define memcpy.
  void append_memcpy(u64 size, Ref source, Ref destination) {
    const Ref callee = _fn.get_con({SymbolAddress{_module.names.intern("memcpy"), 0}});
    const std::array<std::pair<WordLocation, Ref>, 3> words{{
        {{register_ref(ABIReg::a0)}, destination},
        {{register_ref(ABIReg::a1)}, source},
        {{register_ref(ABIReg::a2)}, _fn.get_con({static_cast<i64>(size)})},
    }};
    append_call(callee, words, {});
  }

  void lower_return(Terminator &terminator) {
    if (!terminator.arg) return;
    _builder.set_current_location(terminator.location);
    const Ref value = std::exchange(terminator.arg, {});
    const AbiParam &type = _fn.signature.result;
    if (_locations.result.is_indirect) return append_blit(argument_layout(type, _module), value, _result_address);
    const std::vector<Ref> values = split_into_words(value, type, _locations.result);
    const std::array operands{&terminator.arg, &terminator.rhs};
    for (std::size_t i = 0; i < values.size(); ++i) {
      *operands[i] = _locations.result.words[i].reg;
      _builder.append_instruction({Opcode::Copy, ValueClass::I32, *operands[i], {values[i]}});
    }
  }

  Function &_fn;
  Module &_module;
  Builder _builder;
  // The locations of the function's own parameters and result.
  ArgumentLocations _locations;
  // Set only for an indirect result.
  Ref _result_address;
  // The stack slot starting with the first unnamed argument. Null unless the function is variadic.
  Ref _unnamed_arguments;
  // Allocs inserted by run() at the start of the entry block.
  std::vector<Ins> _allocs;
};
} // namespace

void lower_calls(Function &fn, Module &module) { CallLowering(fn, module).run(); }

} // namespace pepp::tc::backend::riscv
