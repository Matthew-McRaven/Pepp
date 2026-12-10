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
#include <span>
#include <vector>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/integers.h"
#include "core/sim/debugger/register_scanner.hpp"

namespace pep::uarch {
// Return one register definition per named register in the regbank. Constant registers are read-only.
std::vector<RegisterScan::Register> bank_rows();
// Returns the named micro-architectural registers for a given bus size.
std::vector<RegisterScan::Register> hidden_rows(u8 data_bus_bytes);
// Returns one row for the status byte, with a one-bit field per flag.
RegisterScan::Register status_row();
} // namespace pep::uarch
