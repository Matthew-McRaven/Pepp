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

#include <algorithm>
#include <array>
#include <bit>
#include <initializer_list>
#include "core/arch/riscv/isa/rv_base.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/ins.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::riscv {

using ::riscv::ABIReg;

constexpr tac::Ref register_ref(ABIReg reg) { return tac::Ref::reg(tac::RegID{static_cast<u32>(reg)}); }

inline constexpr tac::Ref zero = register_ref(ABIReg::zero);

// The contents of one register.
inline constexpr tac::DataType word{tac::Encoding::Bits, 32};
inline constexpr tac::DataType double_word{tac::Encoding::Bits, 64};

// Returns true if the value fits in the signed 12-bit immediate of an I-type or S-type instruction.
constexpr bool is_immediate(i64 value) { return value >= -2048 && value <= 2047; }

inline constexpr std::array argument_registers{ABIReg::a0, ABIReg::a1, ABIReg::a2, ABIReg::a3,
                                               ABIReg::a4, ABIReg::a5, ABIReg::a6, ABIReg::a7};

class RegisterSet {
public:
  constexpr RegisterSet() = default;
  constexpr RegisterSet(std::initializer_list<ABIReg> registers) {
    for (const ABIReg reg : registers) insert(register_ref(reg).reg_id());
  }
  constexpr bool empty() const { return _bits == 0; }
  constexpr std::size_t size() const { return static_cast<std::size_t>(std::popcount(_bits)); }
  constexpr bool contains(tac::RegID reg) const { return (_bits >> reg.value) & 1; }
  constexpr void insert(tac::RegID reg) { _bits |= u32{1} << reg.value; }
  constexpr void erase(tac::RegID reg) { _bits &= ~(u32{1} << reg.value); }
  constexpr RegisterSet &operator|=(RegisterSet rhs) {
    _bits |= rhs._bits;
    return *this;
  }

private:
  // Bit i is set if the set contains register i.
  u32 _bits = 0;
};

// Breaks cycles of copies, and carries the upper bits of an address.
inline constexpr tac::Ref scratch = register_ref(ABIReg::t6);
// Carries a slot-to-slot move on an edge. The prologue saves ra, so the register is free.
inline constexpr tac::Ref memory_scratch = register_ref(ABIReg::ra);
// Keeps every spill slot within a 12-bit offset of sp, so that a spill store needs no scratch register.
inline constexpr u32 max_spill_bytes = 1024;

// The registers never holding a temporary.
inline constexpr RegisterSet reserved_registers{ABIReg::zero, ABIReg::ra, ABIReg::sp,
                                                ABIReg::gp,   ABIReg::tp, ABIReg::t6};

constexpr bool is_allocatable(tac::Ref ref) {
  return ref.kind == tac::RefKind::Reg && !reserved_registers.contains(ref.reg_id());
}

// The registers overwritable by a call, except ra and the scratch.
inline constexpr RegisterSet caller_saved_registers{ABIReg::t0, ABIReg::t1, ABIReg::t2, ABIReg::t3, ABIReg::t4,
                                                    ABIReg::t5, ABIReg::a0, ABIReg::a1, ABIReg::a2, ABIReg::a3,
                                                    ABIReg::a4, ABIReg::a5, ABIReg::a6, ABIReg::a7};

// Restored by a function before it returns. Includes ra, which a call overwrites.
inline constexpr std::array callee_saved_registers{ABIReg::ra, ABIReg::s0,  ABIReg::s1, ABIReg::s2, ABIReg::s3,
                                                   ABIReg::s4, ABIReg::s5,  ABIReg::s6, ABIReg::s7, ABIReg::s8,
                                                   ABIReg::s9, ABIReg::s10, ABIReg::s11};

// The registers open to temporaries, in the preference order of LLVM's GPR register class.
inline constexpr std::array allocation_order = [] {
  using enum ABIReg;
  std::array<tac::RegID, 26> ret;
  std::ranges::transform(std::array{a0, a1, a2, a3, a4, a5, a6, a7, t0, t1, t2, t3,  t4,
                                    t5, s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11},
                         ret.begin(), [](ABIReg reg) { return register_ref(reg).reg_id(); });
  return ret;
}();

// Returns true for a copy reading an argument or result register.
inline bool is_register_copy(const tac::Ins &ins) {
  return ins.op.opcode == tac::Opcode::Copy && ins.args[0].kind == tac::RefKind::Reg;
}

} // namespace pepp::tc::backend::riscv
