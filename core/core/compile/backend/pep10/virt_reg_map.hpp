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

#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/compile/backend/function_lowering_info.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

// Operands in s, sf, sx and sfx modes count from SP after the prologue.
struct ValueLocation {
  // Null unless the value is in a register.
  regalloc::RegisterID reg;
  // INVALID for a register or a slot address.
  pep::AddrMode mode = pep::AddrMode::INVALID;
  asmb::Operand operand = {};
  // Set if the value is a stack address, not the word stored there.
  std::optional<asmb::Operand> slot_address;
};

inline asmb::Immediate word_immediate(u64 value, asmb::LiteralFormat format = asmb::LiteralFormat::UnsignedDecimal) {
  return {.value = value, .size = word_bytes, .format = format};
}

// Words count from 0 at the least significant, but memory holds the most significant word first.
inline u32 word_offset(u32 size, u32 word) { return size - word_bytes - word * word_bytes; }

// Keeps the integer's low 16 bits.
inline ValueLocation immediate_location(i64 integer) {
  // Immediate::value takes a sign-extended bit pattern.
  const u64 result_bits = bits::sign_extend(static_cast<u64>(integer), word_bytes);
  return {{}, pep::AddrMode::I, word_immediate(result_bits, asmb::LiteralFormat::SignedDecimal)};
}

inline ValueLocation label_location(core::symbol::Entry *label) {
  return {{}, pep::AddrMode::I, asmb::SymbolReference{.target = {.symbol = label}, .size = word_bytes}};
}

// Returns true only for an immediate 0.
inline bool is_zero(const ValueLocation &location) {
  return location.mode == pep::AddrMode::I && is_zero(location.operand);
}

// No mode addresses memory through A, so callers must first push an address held there.
inline ValueLocation memory_location(const ValueLocation &address) {
  if (address.slot_address) return {{}, pep::AddrMode::S, *address.slot_address};
  else if (address.reg == register_x) return {{}, pep::AddrMode::X, word_immediate(0)};
  const pep::AddrMode mode = pep::memory_modes[static_cast<u8>(address.mode)];
  if (mode == pep::AddrMode::INVALID) throw std::logic_error("memory_location: no mode addresses memory through A");
  return {{}, mode, address.operand};
}

// Returns the location of the memory X bytes past an address. Callers must first push an address held in a register.
inline ValueLocation indexed_memory_location(const ValueLocation &address) {
  if (address.slot_address) return {{}, pep::AddrMode::SX, *address.slot_address};
  const pep::AddrMode mode = pep::indexed_memory_modes[static_cast<u8>(address.mode)];
  if (mode == pep::AddrMode::INVALID)
    throw std::logic_error("indexed_memory_location: no mode indexes an address held in a register");
  return {{}, mode, address.operand};
}

// Returns true for a slot address, symbol or integer.
inline bool is_known_address(const ValueLocation &address) {
  return address.slot_address || address.mode == pep::AddrMode::I;
}

inline asmb::Operand with_offset(asmb::Operand operand, u32 offset) {
  if (auto *integer = std::get_if<asmb::Immediate>(&operand)) integer->value += offset;
  else std::get<asmb::SymbolReference>(operand).target.addend += offset;
  return operand;
}

// Adds a byte offset to a known address or a memory operand. An integer wraps to 16 bits, except in a stack location,
// where it may stay negative until MachineIRBuilder adds the bytes pushed below the frame.
inline ValueLocation with_offset(ValueLocation address, u32 offset) {
  if (address.slot_address) {
    address.slot_address = with_offset(*address.slot_address, offset);
    return address;
  }
  address.operand = with_offset(address.operand, offset);
  if (auto *integer = std::get_if<asmb::Immediate>(&address.operand); integer && address.mode != pep::AddrMode::S)
    integer->value = bits::sign_extend(integer->value, word_bytes);
  return address;
}

// The locations of one function's values.
class VirtRegMap {
public:
  // Callers must pass a define_symbols() context and one register per TmpID. Arguments must outlive the map.
  VirtRegMap(const FunctionLoweringInfo &info, const FrameLayout &frame, std::span<core::symbol::Entry *const> labels,
             std::span<const regalloc::RegisterID> registers, asmb::Context &context)
      : _info(info), _frame(frame), _labels(labels), _registers(registers), _context(context) {}

  const FunctionLoweringInfo &info() const { return _info; }
  u32 frame_size() const { return _frame.size; }

  // Returns an immediate 0 for undef.
  ValueLocation location_of(tac::Ref ref) const;
  // Returns nullopt if the temporary has a register or no equivalent memory.
  std::optional<ValueLocation> equivalent_memory_location(tac::TmpID tmp) const;
  // Returns null unless the pointer holds only its index.
  const tac::IndexedAddress *find_indexed_address(tac::TmpID pointer) const;
  // Returns nullopt unless the pointer holds only its index. Callers must load the pointer into X before the access.
  std::optional<ValueLocation> indexed_location(tac::Ref pointer) const;
  // Word 0 is the least significant. Throws std::logic_error for a temporary with a register.
  ValueLocation word_location(tac::Ref ref, u32 word) const;
  // Returns the stack location a number of bytes into the temporary's slot.
  ValueLocation slot_location(tac::TmpID tmp, i64 offset = 0) const;
  // Returns the location of the hidden result pointer passed by the caller.
  ValueLocation hidden_pointer_location() const;
  // Returns the address of the first unnamed argument of a variadic function.
  ValueLocation unnamed_arguments_address() const;
  // Returns null for a temporary in memory.
  regalloc::RegisterID assigned_register(tac::TmpID tmp) const { return _registers[tmp.value]; }
  bool has_slot_label(tac::TmpID tmp) const { return _labels[tmp.value]; }
  // Returns true if the register holds a value live after the point, other than the instruction's result.
  bool is_register_used(regalloc::RegisterID reg, tac::ProgramPoint point) const;
  bool is_read(tac::TmpID tmp) const;
  // Callers must assign the final frame layout first.
  bool shares_slot(tac::Ref ref, tac::TmpID tmp) const;

private:
  ValueLocation location_of(const tac::BaseOffset &value) const;
  // Returns an immediate location for the symbol's address plus a byte offset.
  ValueLocation symbol_location(bts::StringID name, i64 offset) const;

  const FunctionLoweringInfo &_info;
  // Not final in a dry run, which reads only the size.
  const FrameLayout &_frame;
  // Indexed by TmpID. Null for a temporary that needs no slot even with every value in memory.
  std::span<core::symbol::Entry *const> _labels;
  // Indexed by TmpID.
  std::span<const regalloc::RegisterID> _registers;
  asmb::Context &_context;
};

} // namespace pepp::tc::backend::pep10
