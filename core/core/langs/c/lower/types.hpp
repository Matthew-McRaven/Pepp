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
#include "core/compile/ssa/value_class.hpp"
#include "core/langs/c/data_layout.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// Returns the class of a temporary holding a pointer, or an integer type with no padding bits (e.g., int), or nullopt
// for any other type (e.g., _Bool, char, double).
std::optional<ssa::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept;

} // namespace pepp::tc::c
