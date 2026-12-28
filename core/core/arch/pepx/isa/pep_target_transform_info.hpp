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

#include "core/arch/target_transform_info.hpp"

namespace pep {
inline constexpr pepp::tc::TargetTransformInfo target_transform_info{
    .element_address_cost = 4,
    .constant_offset_cost = 3,
    .index_load_cost = 1,
    .max_mul_adds = {0, 0, 3, 0, 1},
};
} // namespace pep
