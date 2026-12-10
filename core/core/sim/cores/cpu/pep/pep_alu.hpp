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
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/integers.h"

namespace pep::uarch {
struct AluResult {
  u8 value = 0;
  bool n = false, z = false, v = false, c = false;
};

AluResult evaluate_alu(AluFunction function, u8 a, u8 b, bool carry_in);
} // namespace pep::uarch
