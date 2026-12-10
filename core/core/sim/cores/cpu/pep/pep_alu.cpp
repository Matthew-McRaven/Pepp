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
#include "core/sim/cores/cpu/pep/pep_alu.hpp"

pep::uarch::AluResult pep::uarch::evaluate_alu(AluFunction function, u8 a, u8 b, bool carry_in) {
  using enum AluFunction;
  AluResult ret;
  switch (function) {
  case A:
    ret.value = a;
    break;
    // Re-arrange these functions to avoid duplicate math.
  case APlusB:
    carry_in = false;
    // Makes this easier to read, sorry everyone.
    goto _add;
  case APlusNotBPlus1: carry_in = true; [[fallthrough]];
  case APlusNotBPlusCin: b = ~b; [[fallthrough]];
  case APlusBPlusCin:
  _add:
    {
      const u16 sum = a + b + (carry_in ? 1 : 0);
      ret.value = static_cast<u8>(sum);
      ret.c = sum > 0xFF;
      // Overflow when a and b have the same sign but the result has a different one.
      ret.v = ((a ^ ret.value) & (b ^ ret.value) & 0x80) != 0;
      break;
    }
  case AAndB: ret.value = a & b; break;
  case ANandB: ret.value = ~(a & b); break;
  case AOrB: ret.value = a | b; break;
  case ANorB: ret.value = ~(a | b); break;
  case AXorB: ret.value = a ^ b; break;
  case NotA: ret.value = ~a; break;
  case AslA:
    ret.value = a << 1;
    ret.c = (a & 0x80) != 0;
    // overflow if a[0] != a[1]
    ret.v = ((ret.value ^ a) & 0x80) != 0;
    break;
  case RolA:
    ret.value = (a << 1) | (carry_in ? 1 : 0);
    ret.c = (a & 0x80) != 0;
    break;
  case AsrA:
    ret.value = (a >> 1) | (a & 0x80);
    ret.c = (a & 1) != 0;
    break;
  case RorA:
    ret.value = (a >> 1) | (carry_in ? 0x80 : 0);
    ret.c = (a & 1) != 0;
    break;
  case Zero: return {.value = 0, .n = (a & 0x8) != 0, .z = (a & 0x4) != 0, .v = (a & 0x2) != 0, .c = (a & 0x1) != 0};
  }
  ret.n = (ret.value & 0x80) != 0;
  ret.z = ret.value == 0;
  return ret;
}
