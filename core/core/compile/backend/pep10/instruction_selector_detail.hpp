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
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/machine_ir_builder.hpp"
#include "core/compile/backend/pep10/unsupported.hpp"
#include "core/compile/backend/pep10/virt_reg_map.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/math/bitmanip/mask.hpp"

// Only the instruction_selector*.cpp files include this header.
namespace pepp::tc::backend::pep10::detail {
using enum pep::SharedOpBehavior;

inline constexpr u32 word_bits = 8 * word_bytes;

inline pep::SharedOpBehavior arithmetic_behavior(tac::Opcode opcode) {
  switch (opcode) {
  case tac::Opcode::Add: return ADD;
  case tac::Opcode::Sub: return SUB;
  case tac::Opcode::And: return AND;
  case tac::Opcode::Or: return OR;
  case tac::Opcode::Xor: return XOR;
  default: unsupported(fmt::format("the operation {}", tac::opcode_info(opcode).name));
  }
}

// Callers must not pass void.
inline u32 promoted_size(tac::DataType type, const DataLayout &layout) {
  return tac::size_of(tac::promoted_class(type, layout).value());
}

// Returns true for a signed or unsigned type narrower than its promoted class. The caller extends such an argument and
// the callee extends such a result, so the receiver may read every bit.
inline bool needs_extension(tac::DataType type, const DataLayout &layout) {
  using namespace bits;
  const bool has_signedness = any(type.encoding & (tac::Encoding::Signed | tac::Encoding::Unsigned));
  return has_signedness && type.bits < 8 * promoted_size(type, layout);
}

inline bool is_signed(tac::DataType type) {
  using namespace bits;
  return any(type.encoding & tac::Encoding::Signed);
}

struct ScratchRegister {
  regalloc::RegisterID reg;
  // True if the caller must pop the register afterward.
  bool pushed = false;
};

void load(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref ref, regalloc::RegisterID reg);
// Pops the register if live after the point, or else drops its word. Callers must restore in reverse order of pushes.
void restore(const VirtRegMap &vrm, MachineIRBuilder &builder, regalloc::RegisterID reg, tac::ProgramPoint point);
// Returns the result's register, or else a dying operand's, or else a scavenged one.
ScratchRegister scratch_register(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins,
                                 tac::ProgramPoint point);
// Returns the first unused of A and X, or else pushes and returns A.
ScratchRegister scavenge_register(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::ProgramPoint point);
// Returns the value's register, or else a scavenged one. Callers must load the value into the register.
ScratchRegister register_for_value(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref ref,
                                   tac::ProgramPoint point);
// Callers must pass shl, shr or sar, a count from 0 to 15, and a word in memory or in an immediate.
void append_shifted_word(MachineIRBuilder &builder, tac::Opcode opcode, const ValueLocation &from,
                         regalloc::RegisterID reg, u32 count);
// Sets every bit of the register to its sign bit.
void append_sign_copies(MachineIRBuilder &builder, regalloc::RegisterID reg);

// Each select_*() preserves the registers live after its instruction or terminator.

// Computes an i32 or i64 result a word at a time from word 0.
void select_wide_arithmetic(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins,
                            tac::ProgramPoint point);
void select_wide_access(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point);
// For a trunc, copies only the low words that fit the result.
void select_wide_copy(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point);
// Callers must pass a count below the width.
void select_wide_shift(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point,
                       u32 count);
// Overwrites the register. Callers must pass the memory operand of the first byte.
void append_word_stores(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref value, u32 size,
                        const ValueLocation &memory, regalloc::RegisterID scratch);
// Stores sign copies for a signed data type, and 0 otherwise, from the given word up. Overwrites the register.
// Callers must load the word below the given one into the register.
void append_high_words(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins,
                       regalloc::RegisterID scratch, u32 first_word);
// Passes must leave every blit whole, so that we can later also call a runtime helper from here.
void select_blit(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point);
// An aggregate or 8-byte result goes to the memory of the call's temporary, or above the arguments if there is none.
void select_call(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point);
// Overwrites A and X.
void append_return_value(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref value);
void select_cmp(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point);
// Omits any BR to the next block. Callers must pass the block placed next, or null after the last one.
void select_terminator(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Terminator &terminator,
                       tac::ProgramPoint point, const tac::Block *next);

} // namespace pepp::tc::backend::pep10::detail
