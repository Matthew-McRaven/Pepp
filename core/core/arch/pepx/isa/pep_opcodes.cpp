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
#include "pep_opcodes.hpp"

namespace pep {
namespace {
constexpr u8 nz_bits = mask_of(StatusBit::N) | mask_of(StatusBit::Z);
constexpr u8 nzvc_bits = nz_bits | mask_of(StatusBit::V) | mask_of(StatusBit::C);
constexpr u8 all_bits = mask_of(Register::A) | mask_of(Register::X) | nzvc_bits;

// Returns the registers and flags read by a behavior, omitting the X read by indexed addressing.
u8 read_by_behavior(Operation op) {
  using enum SharedOpBehavior;
  switch (op.opcode) {
  case MOVFLGA: return nzvc_bits;
  case MOVAFLG: [[fallthrough]];
  case MOVASP: return mask_of(Register::A);
  case NEG: [[fallthrough]];
  case ASL: [[fallthrough]];
  case ASR: [[fallthrough]];
  case ADD: [[fallthrough]];
  case SUB: [[fallthrough]];
  case SUB_PEP9: [[fallthrough]];
  case NOT: [[fallthrough]];
  case AND: [[fallthrough]];
  case OR: [[fallthrough]];
  case XOR: [[fallthrough]];
  case CPW: [[fallthrough]];
  case CPW_PEP9: [[fallthrough]];
  case CPB: [[fallthrough]];
  case LDB_PEP9: [[fallthrough]];
  case STW: [[fallthrough]];
  case STB: return mask_of(op.target);
  case ROL: [[fallthrough]];
  case ROR: return mask_of(op.target) | mask_of(StatusBit::C);
  case BRLE: [[fallthrough]];
  case BRGT: return nz_bits;
  case BRLT: [[fallthrough]];
  case BRGE: return mask_of(StatusBit::N);
  case BREQ: [[fallthrough]];
  case BRNE: return mask_of(StatusBit::Z);
  case BRV: return mask_of(StatusBit::V);
  case BRC: return mask_of(StatusBit::C);
  case MOVSPA: [[fallthrough]];
  case LDW: [[fallthrough]];
  case LDB: [[fallthrough]];
  case BR: [[fallthrough]];
  case CALL: [[fallthrough]];
  case RET: [[fallthrough]];
  case ADDSP: [[fallthrough]];
  case SUBSP: [[fallthrough]];
  case HW_NOP: [[fallthrough]];
  case SRET: [[fallthrough]];
  case RETTR: return 0;
  default: return all_bits; // A trap handler may read any register or flag.
  }
}
} // namespace

u8 registers_read(Operation op) {
  using enum AddrMode;
  const bool indexed = op.addr_mode == X || op.addr_mode == SX || op.addr_mode == SFX;
  return read_by_behavior(op) | (indexed ? mask_of(Register::X) : 0);
}

u8 registers_written(Operation op) {
  using enum SharedOpBehavior;
  switch (op.opcode) {
  case MOVFLGA: [[fallthrough]];
  case MOVSPA: return mask_of(Register::A);
  case MOVAFLG: [[fallthrough]];
  case CPW: [[fallthrough]];
  case CPW_PEP9: [[fallthrough]];
  case CPB: return nzvc_bits;
  case NEG: [[fallthrough]];
  case ASL: [[fallthrough]];
  case ASR: [[fallthrough]];
  case ADD: [[fallthrough]];
  case SUB: [[fallthrough]];
  case SUB_PEP9: return mask_of(op.target) | nzvc_bits;
  case ROL: [[fallthrough]];
  case ROR: return mask_of(op.target) | nz_bits | mask_of(StatusBit::C);
  case NOT: [[fallthrough]];
  case AND: [[fallthrough]];
  case OR: [[fallthrough]];
  case XOR: [[fallthrough]];
  case LDW: [[fallthrough]];
  case LDB: [[fallthrough]];
  case LDB_PEP9: return mask_of(op.target) | nz_bits;
  case SRET: [[fallthrough]];
  case RETTR: return all_bits;
  default: return 0;
  }
}
} // namespace pep
