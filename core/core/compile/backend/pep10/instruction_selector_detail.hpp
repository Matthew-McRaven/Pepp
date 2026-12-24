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

#include <fmt/format.h>
#include <stdexcept>
#include <string_view>
#include <variant>
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/math/bitmanip/mask.hpp"

// Only the instruction_selector*.cpp files include this header.
namespace pepp::tc::backend::pep10::detail {
using enum pep::SharedOpBehavior;

inline constexpr u32 word_bits = 8 * word_bytes;

[[noreturn]] inline void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("InstructionSelector: {} is not supported", what));
}

inline pep::SharedOpBehavior load_behavior(u8 bytes) { return bytes == 1 ? LDB : LDW; }

inline pep::SharedOpBehavior store_behavior(u8 bytes) { return bytes == 1 ? STB : STW; }

inline pep::SharedOpBehavior arithmetic_behavior(ssa::Op op) {
  switch (op) {
  case ssa::Op::Add: return ADD;
  case ssa::Op::Sub: return SUB;
  case ssa::Op::And: return AND;
  case ssa::Op::Or: return OR;
  case ssa::Op::Xor: return XOR;
  default: unsupported(fmt::format("the operation {}", ssa::op_info(op).name));
  }
}

// Returns the size of the class that a value of the type has in a temporary. Callers must not pass void.
inline u32 promoted_size(ssa::DataType type, const c::DataLayout &layout) {
  return ssa::size_of(ssa::promoted_class(type, layout).value());
}

// Returns true for a signed or unsigned type narrower than its promoted class. A caller extends an argument of such a
// type, and a callee extends such a result, so the receiver may read every bit of the class.
inline bool needs_extension(ssa::DataType type, const c::DataLayout &layout) {
  using namespace bits;
  const bool has_signedness = any(type.encoding & (ssa::Encoding::Signed | ssa::Encoding::Unsigned));
  return has_signedness && type.bits < 8 * promoted_size(type, layout);
}

inline Immediate word_immediate(u64 value, Radix radix = Radix::UnsignedDecimal) {
  return {.value = value, .size = word_bytes, .radix = radix};
}

// Returns the byte offset of a wide value's word, counting from 0 at the least significant. Memory holds the most
// significant word first.
inline u32 word_offset(u32 size, u32 word) { return size - word_bytes - word * word_bytes; }

// Returns an immediate location for the low 16 bits of the integer.
inline ValueLocation immediate_location(i64 integer) {
  // Immediate::value takes a sign-extended bit pattern.
  const u64 result_bits = bits::sign_extend(static_cast<u64>(integer), word_bytes);
  return {{}, pep::AddrMode::I, word_immediate(result_bits, Radix::SignedDecimal)};
}

// Returns true if the location is an immediate 0.
inline bool is_zero(const ValueLocation &location) {
  const auto *immediate = std::get_if<Immediate>(&location.operand);
  return location.mode == pep::AddrMode::I && immediate && immediate->value == 0;
}

// Returns the location of the memory at an address. No mode addresses memory through A, so callers must first push an
// address held there.
inline ValueLocation memory_location(const ValueLocation &address) {
  if (address.is_slot_address) return {{}, pep::AddrMode::S, address.operand};
  else if (address.reg == register_x) return {{}, pep::AddrMode::X, word_immediate(0)};
  else if (address.mode == pep::AddrMode::I) return {{}, pep::AddrMode::D, address.operand};
  else if (address.mode == pep::AddrMode::S) return {{}, pep::AddrMode::SF, address.operand};
  else throw std::logic_error("InstructionSelector: no mode addresses memory through A");
}

// Returns the location of the memory X bytes past an address. Callers must first push an address held in a register.
inline ValueLocation indexed_memory_location(const ValueLocation &address) {
  if (address.is_slot_address) return {{}, pep::AddrMode::SX, address.operand};
  else if (address.mode == pep::AddrMode::I) return {{}, pep::AddrMode::X, address.operand};
  else if (address.mode == pep::AddrMode::S) return {{}, pep::AddrMode::SFX, address.operand};
  else throw std::logic_error("InstructionSelector: no mode indexes an address held in a register");
}

// Returns true for a slot address, symbol or integer.
inline bool is_known_address(const ValueLocation &address) {
  return address.is_slot_address || address.mode == pep::AddrMode::I;
}

inline Operand with_offset(Operand operand, u32 offset) {
  if (auto *integer = std::get_if<Immediate>(&operand)) integer->value += offset;
  else std::get<SymbolReference>(operand).target.addend += offset;
  return operand;
}

// Returns a known address, or a memory operand in s, d or x mode, plus a byte offset. An integer address wraps to 16
// bits. An s mode offset keeps all 64, since it may be negative until place() adds _pushed.
inline ValueLocation with_offset(ValueLocation address, u32 offset) {
  address.operand = with_offset(address.operand, offset);
  if (auto *integer = std::get_if<Immediate>(&address.operand); integer && address.mode != pep::AddrMode::S)
    integer->value = bits::sign_extend(integer->value, word_bytes);
  return address;
}

} // namespace pepp::tc::backend::pep10::detail
