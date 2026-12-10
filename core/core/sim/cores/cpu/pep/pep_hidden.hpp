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
#include <utility>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/integers.h"
#include "core/sim/memory/ram/dense.hpp"

// All inlined because they are on the critical path for simulation speed.
// Compiler ought to be able to optimize out the actual calls.
namespace pep::uarch {
inline u8 read_hidden(const Dense &bank, HiddenRegister reg, const Operation &op) {
  u8 ret = 0;
  (void)bank.read(std::to_underlying(reg), {&ret, 1}, op);
  return ret;
}

inline void write_hidden(Dense &bank, HiddenRegister reg, u8 value, const Operation &op) {
  (void)bank.write(std::to_underlying(reg), {&value, 1}, op);
}

inline u16 read_micro_pc(const Dense &bank, const Operation &op) {
  u8 bytes[2] = {};
  (void)bank.read(std::to_underlying(HiddenRegister::MicroPC), {bytes, 2}, op);
  return (bytes[0] << 8) | bytes[1];
}

inline void write_micro_pc(Dense &bank, u16 value, const Operation &op) {
  const u8 bytes[2] = {static_cast<u8>(value >> 8), static_cast<u8>(value)};
  (void)bank.write(std::to_underlying(HiddenRegister::MicroPC), {bytes, 2}, op);
}
} // namespace pep::uarch
