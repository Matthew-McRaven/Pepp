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
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Returns the composite of two compatible types (C23 6.2.7p3), or nullopt if the types are incompatible (C23 6.2.7p1,
// 6.7.3p11, 6.7.6.1p2, 6.7.6.2p6, 6.7.6.3p14).
std::optional<QualifiedType> composite_type(QualifiedType lhs, QualifiedType rhs, TypeInfo &types,
                                            const BuiltinTypes &builtins);

// Returns true if the types are compatible (C23 6.2.7p1). Builds the composite type, so it may add types to the
// interner.
bool are_compatible(TypeRef lhs, TypeRef rhs, TypeInfo &types, const BuiltinTypes &builtins);

// Returns true if the types are compatible, where a difference in qualifiers makes them incompatible (C23 6.7.3p11).
bool are_compatible(QualifiedType lhs, QualifiedType rhs, TypeInfo &types, const BuiltinTypes &builtins);

} // namespace pepp::tc::c
