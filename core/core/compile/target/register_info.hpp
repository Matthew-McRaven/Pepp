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

#include <optional>
#include <string_view>
#include "core/architectures.hpp"
#include "core/integers.h"

namespace pepp::tc {

// Returns the ABI name (e.g., a0), or an empty string if the architecture has no such register.
std::string_view register_name(Architecture arch, u32 number) noexcept;
// Accepts an ABI or architectural name (e.g., a0 or x10).
std::optional<u32> find_register(Architecture arch, std::string_view name) noexcept;

} // namespace pepp::tc
