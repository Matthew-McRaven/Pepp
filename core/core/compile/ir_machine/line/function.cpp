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
#include "core/compile/ir_machine/line/function.hpp"

pepp::tc::MachineFunction::MachineFunction(std::span<MachineIR *const> lines) : lines(lines) {}

int pepp::tc::MachineFunction::type() const { return TYPE; }

std::span<pepp::tc::MachineIR *const> pepp::tc::MachineFunction::children() const { return lines; }
