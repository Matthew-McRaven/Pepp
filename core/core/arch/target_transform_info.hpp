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

#include <array>
#include "core/architectures.hpp"
#include "core/integers.h"

namespace pepp::tc {

// A target's costs, counted in instructions.
struct TargetTransformInfo {
  // Computing the address of an array element from its base and index.
  float element_address_cost = 0;
  // Adding a constant to an address.
  float constant_offset_cost = 0;
  // Loading the index register of an indexed addressing mode.
  float index_load_cost = 0;
  // Indexed by operand size in bytes. The most adds and subs worth placing instead of a mul.
  std::array<u8, 9> max_mul_adds = {};
};

// Returns zeros, meaning unknown costs, for a non-Pep architecture.
TargetTransformInfo find_target_transform_info(Architecture arch);

} // namespace pepp::tc
