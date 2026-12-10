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
#include <optional>
#include <span>
#include "core/arch/pepx/isa/pep_instructions.hpp"
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/arch/pepx/pep_arch.hpp"
#include "core/integers.h"

namespace pep {
// The addresses of the memory words holding the CPU's stack pointers and entry points.
struct VectorAddresses {
  u16 system_sp = 0;
  u16 trap_pc = 0;
  // The address of the word copied into SP at boot.
  u16 boot_sp = 0;
  // The address of the word copied into PC at boot. If empty, PC starts at 0.
  std::optional<u16> boot_pc = std::nullopt;
};

// The tables differing between Pep ISAs, so that one CPU model can execute any of them.
struct ISADescription {
  std::span<const InstructionDefinition> instructions;
  const OpcodePlane *opcodes = nullptr;
  // Locates the vectors of an OS burned at address burn. ISAs with fixed vectors ignore it.
  VectorAddresses (*vectors)(u16 burn) = nullptr;
};

// Returns nullptr for Pep/8, which has no ISA tables.
const ISADescription *description_of(ISA isa);
} // namespace pep
