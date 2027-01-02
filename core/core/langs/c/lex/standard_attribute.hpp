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
#include <optional>
#include <string_view>
#include "core/integers.h"

namespace pepp::tc::c {

// <standard-attribute> (C23 6.7.12.1p2)
enum class StandardAttribute : u8 {
  Deprecated,
  Fallthrough,
  MaybeUnused,
  Nodiscard,
  Noreturn,
  Reproducible,
  Unsequenced
};

struct StandardAttributeInfo {
  std::string_view name;
  // The value of __has_c_attribute.
  u32 date;
};

// Indexed by StandardAttribute.
inline constexpr std::array<StandardAttributeInfo, 7> standard_attributes = {{
    {"deprecated", 201904},   // C23 6.7.12.4p4
    {"fallthrough", 201910},  // C23 6.7.12.5p2
    {"maybe_unused", 202106}, // C23 6.7.12.3p3
    {"nodiscard", 202003},    // C23 6.7.12.2p2
    {"noreturn", 202202},     // C23 6.7.12.6p5
    {"reproducible", 202207}, // C23 6.7.12.7.1p2
    {"unsequenced", 202207},  // C23 6.7.12.7.2p2
}};

constexpr std::string_view name_of(StandardAttribute attribute) noexcept {
  return standard_attributes[static_cast<std::size_t>(attribute)].name;
}

// Returns the standard attribute matching an attribute token without a prefix, or nullopt.
std::optional<StandardAttribute> find_standard_attribute(std::string_view token);

} // namespace pepp::tc::c
