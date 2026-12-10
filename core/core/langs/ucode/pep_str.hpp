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
#include <string>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/langs/ucode/pep_ir.hpp"

namespace pep::ucode {
// Return signals in Signal order, with clocks after a semicolon (e.g., A=1, C=2; NCk, SCk).
std::string format(const uarch::ControlWord &controls);
// Return a test as written in a UnitPre or UnitPost line (e.g., Mem[0x0010]=0xFE).
std::string format(const Test &test, const uarch::Description &desc);
// Return the canonical form of a line, without a trailing newline.
std::string format(const Line &line, const uarch::Description &desc);

enum class FormatStyle {
  Source,  // Omit cycle numbers.
  Listing, // With cycle numbers
};
std::string format(const Program &program, const uarch::Description &desc, FormatStyle style = FormatStyle::Source);
} // namespace pep::ucode
