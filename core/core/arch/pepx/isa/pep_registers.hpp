/*
 * /Copyright (c) 2026. Stanley Warford, Matthew McRaven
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
#include <stdexcept>
#include <utility>
#include "core/integers.h"

namespace pep {
// Registers available in any Pep architecture
enum class Register : u8 { A, X, SP, PC, IS, OS, INVALID };

// Returns a register's DWARF number. No ABI document assigns the numbers, so follow the order of Register.
constexpr u16 dwarf_register_number(Register reg) {
  if (reg >= Register::INVALID) throw std::logic_error("dwarf_register_number: not a register");
  return std::to_underlying(reg);
}

enum class StatusBit : u8 { N, Z, V, C, INVALID };
} // namespace pep
