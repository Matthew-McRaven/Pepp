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

#include <cstddef>
#include <optional>
#include "core/compile/ir_tac/ins.hpp"

namespace pepp::tc::tac {

// A range of bytes read or written by an instruction.
struct MemoryAccess {
  Ref address;
  // In bytes.
  u32 size = 0;
};

// Returns the bytes read by a Load or Blit, or nullopt for any other instruction.
std::optional<MemoryAccess> read_access(const Ins &ins);
// Returns the bytes written by a Store or Blit, or nullopt for any other instruction.
std::optional<MemoryAccess> write_access(const Ins &ins);

// Returns the index in Ins::args of the address of a Load or Store.
inline std::size_t address_operand(Opcode opcode) { return opcode == Opcode::Store ? 1 : 0; }

// Returns true for a load through the address, or for a store of any other value through it.
bool is_load_or_store_at(const Ins &ins, TmpID address);

// A Load with a data type always widens.
bool is_extending(const Ins &load);

// Returns the operation converting a value of the class to the load's result. Callers must pass an integer class for an
// extending load, and otherwise a class as wide as the result.
Operation load_replacement(const Ins &load, ValueClass cls);

} // namespace pepp::tc::tac
