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
// Returns the bytes needed to hold every row. Each row's loc must be an Address.
u8 bank_bytes(std::span<const RegisterScan::Register> rows);

// Returns a row for each register in the main register bank.
std::vector<RegisterScan::Register> bank_rows(std::span<const BankRegister> registers);
// Returns one row for the csr byte, with a field per flag within it.
std::vector<RegisterScan::Register> csr_rows();
// Returns rows for MAR, the MDRs, the micro-PC, and the memory cycle.
std::vector<RegisterScan::Register> hidden_rows(std::span<const BankRegister> hidden);
} // namespace pep::uarch
