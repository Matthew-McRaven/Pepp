/*
 * /Copyright (c) 2023-2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once
#include <array>
#include <initializer_list>
#include <stdexcept>
#include <utility>
#include "core/arch/pepx/isa/pep_registers.hpp"
#include "core/architectures.hpp"
#include "core/integers.h"
namespace pep {
// The possible simulation behaviors of the pep CPU, formed by a union over all instructions of Pep8, 9, and 10.
enum class SharedOpBehavior : u8 {
  INVALID = 0,
  STOP,
  UNIMPL,
  RET,
  RETN,
  SRET,
  // Like SRET, except the trap frame lacks OS.
  RETTR,
  MOVFLGA,
  MOVAFLG,
  MOVSPA,
  MOVASP,
  HW_NOP,
  NEG,
  ASL,
  ASR,
  NOT,
  ROL,
  ROR,
  BR,
  BRLE,
  BRLT,
  BREQ,
  BRNE,
  BRGE,
  BRGT,
  BRV,
  BRC,
  CALL,
  SCALL,
  // Different from SCALL in that it must clear X register.
  NONUNARY_TRAP,
  // Like NONUNARY_TRAP, except OS is not fetched automatically.
  UNARY_TRAP,
  ADDSP,
  SUBSP,
  ADD,
  SUB,
  // Like SUB, except C is the carry out of adding the operand's 16-bit negation, so subtracting 0 clears C.
  SUB_PEP9,
  AND,
  OR,
  XOR,
  CPW,
  // Like CPW, except C is computed as for SUB_PEP9.
  CPW_PEP9,
  CPB,
  LDW,
  LDB,
  // Like LDB, except the register's high byte is kept.
  LDB_PEP9,
  STW,
  STB,
  // Must be last, by convention!
  MAX_VALUE
};

// At the hardware level, the addressing modes for the instructions.
enum class AddrMode : u8 {
  Unary, // Unary
  I,     // Immediate
  D,     // Direct
  N,     // Indirect
  S,     // Stack
  SF,    // Stack deferred
  X,     // Indexed
  SX,    // Stack indexed
  SFX,   // Stack deferred indexed
  INVALID,
};

// Bit (1 << mode) for each AddrMode in a set.
using AddrModeMask = u16;
constexpr AddrModeMask mask_of(AddrMode mode) { return static_cast<AddrModeMask>(1u << static_cast<u8>(mode)); }

// Returns a table mapping the first mode of each pair to the second, and every other mode to INVALID.
constexpr auto addr_mode_table(std::initializer_list<std::pair<AddrMode, AddrMode>> pairs) {
  std::array<AddrMode, static_cast<std::size_t>(AddrMode::INVALID) + 1> ret;
  ret.fill(AddrMode::INVALID);
  for (const auto &[from, to] : pairs) ret[static_cast<std::size_t>(from)] = to;
  return ret;
}
// Indexed by the mode loading an address. The mode reading the memory at that address, or INVALID if no mode does.
inline constexpr auto memory_modes =
    addr_mode_table({{AddrMode::I, AddrMode::D}, {AddrMode::D, AddrMode::N}, {AddrMode::S, AddrMode::SF}});
// Like memory_modes, but the mode also adds X to the address.
inline constexpr auto indexed_memory_modes =
    addr_mode_table({{AddrMode::I, AddrMode::X}, {AddrMode::S, AddrMode::SFX}});

// Bits 0 to 5 of a mask are A, X, N, Z, V and C, in that order. SP, PC, IS and OS have no mask bit.
constexpr u8 mask_of(Register reg) {
  if (reg != Register::A && reg != Register::X) throw std::logic_error("Only A and X have a mask bit");
  return static_cast<u8>(1u << static_cast<u8>(reg));
}
constexpr u8 mask_of(StatusBit bit) {
  if (bit == StatusBit::INVALID) throw std::logic_error("Invalid status bit has no mask bit");
  return static_cast<u8>(1u << (static_cast<u8>(Register::X) + 1 + static_cast<u8>(bit)));
}
inline constexpr u8 nz_bits = mask_of(StatusBit::N) | mask_of(StatusBit::Z);
inline constexpr u8 nzvc_bits = nz_bits | mask_of(StatusBit::V) | mask_of(StatusBit::C);
inline constexpr u8 all_bits = mask_of(Register::A) | mask_of(Register::X) | nzvc_bits;

// How to interpret the low bits of the opcode?
enum class LowBitSpecifiers {
  None,
  A,
  AAA,
  NNN,
  RAAA,
};

using TargetRegister = Register;

struct Operation {
  SharedOpBehavior behavior = SharedOpBehavior::INVALID;
  AddrMode addr_mode = AddrMode::INVALID;
  TargetRegister target = Register::INVALID;
};

using OpcodePlane = std::array<Operation, 256>;

constexpr bool is_unary(Operation op) { return op.addr_mode == AddrMode::Unary; }
constexpr bool is_trap(SharedOpBehavior op) {
  return op == SharedOpBehavior::NONUNARY_TRAP || op == SharedOpBehavior::UNARY_TRAP || op == SharedOpBehavior::SCALL;
}
constexpr bool is_trap(Operation op) { return is_trap(op.behavior); }
// Calls and traps both push a return address, which matters to the debugger's step modes.
constexpr bool is_call(SharedOpBehavior op) { return op == SharedOpBehavior::CALL || is_trap(op); }
constexpr bool is_store(SharedOpBehavior op) { return op == SharedOpBehavior::STW || op == SharedOpBehavior::STB; }
// Returns true if execution may continue somewhere other than the following instruction.
constexpr bool is_control_transfer(SharedOpBehavior op) {
  using enum SharedOpBehavior;
  switch (op) {
  case RET: [[fallthrough]];
  case RETN: [[fallthrough]];
  case SRET: [[fallthrough]];
  case RETTR: [[fallthrough]];
  case BR: [[fallthrough]];
  case BRLE: [[fallthrough]];
  case BRLT: [[fallthrough]];
  case BREQ: [[fallthrough]];
  case BRNE: [[fallthrough]];
  case BRGE: [[fallthrough]];
  case BRGT: [[fallthrough]];
  case BRV: [[fallthrough]];
  case BRC: return true;
  default: return is_call(op);
  }
}
constexpr u8 operand_width(Operation op) {
  if (is_unary(op)) return 0;
  switch (op.behavior) {
  case SharedOpBehavior::LDB:
  case SharedOpBehavior::LDB_PEP9:
  case SharedOpBehavior::CPB: return 1;
  default: return 2;
  }
}
// Returns the mask_of bits of the registers and flags read by the instruction.
u8 registers_read(Operation op);
// Returns the mask_of bits of the registers and flags written by the instruction. Traps return none.
u8 registers_written(Operation op);
constexpr bool operand_is_signed(Operation op) {
  using enum AddrMode;
  switch (op.addr_mode) {
  case I: [[fallthrough]];
  case S: [[fallthrough]];
  case SF: [[fallthrough]];
  case SX: [[fallthrough]];
  case SFX: return true;
  default: return false;
  }
}

}; // namespace pep