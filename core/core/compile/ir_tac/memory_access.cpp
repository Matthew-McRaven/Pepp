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

#include "core/compile/ir_tac/memory_access.hpp"

namespace pepp::tc::tac {

std::optional<MemoryAccess> read_access(const Ins &ins) {
  if (ins.op.opcode == Opcode::Load) return MemoryAccess{ins.args[0], load_store_size(ins)};
  else if (ins.op.opcode == Opcode::Blit) return MemoryAccess{ins.args[0], ins.op.size()};
  return std::nullopt;
}

std::optional<MemoryAccess> write_access(const Ins &ins) {
  if (ins.op.opcode == Opcode::Store) return MemoryAccess{ins.args[1], load_store_size(ins)};
  else if (ins.op.opcode == Opcode::Blit) return MemoryAccess{ins.args[1], ins.op.size()};
  return std::nullopt;
}

bool is_load_or_store_at(const Ins &ins, TmpID address) {
  if (ins.op.opcode != Opcode::Load && ins.op.opcode != Opcode::Store) return false;
  const std::size_t operand = address_operand(ins.op.opcode);
  return ins.args[operand] == Ref::tmp(address) && ins.args[1 - operand] != Ref::tmp(address);
}

bool is_extending(const Ins &load) { return load.op.type().bits != 0; }

Operation load_replacement(const Ins &load, ValueClass cls) {
  if (is_extending(load)) return {Opcode::Ext, load.op.type()};
  return is_integer(load.cls) == is_integer(cls) ? Opcode::Copy : Opcode::Bitcast;
}

} // namespace pepp::tc::tac
