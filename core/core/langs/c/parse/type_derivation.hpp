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
#include <span>
#include "core/langs/c/parse/declarator.hpp"

namespace pepp::tc::c {

// Returns the interned array type. Rejects a function element, an incomplete element, an element with a flexible array
// member, and an array larger than SIZE_MAX bytes (C23 6.2.5p28). Errors point to the given location.
QualifiedType derive_array_type(const ArrayType &array, SourceSite site, CompileContext &ctx);

// Returns the type derived from a base type by declarator chunks (C23 6.7.6.1p1, 6.7.6.2p3, 6.7.6.3p4). Rejects
// 'static' and qualifiers in every array's brackets (C23 6.7.6.2p1).
QualifiedType derive_type(QualifiedType base, std::span<const DeclaratorChunk> chunks, CompileContext &ctx);

struct ParameterType {
  QualifiedType type;
  // The variable length array type replaced by the pointer type, without typedef names, or null.
  const ArrayType *variable_length_array;
};

// Returns the type of a parameter after the adjustment of C23 6.7.6.3p6-7, with the outermost array's qualifiers on the
// resulting pointer. Rejects 'static' or qualifiers in any other array (C23 6.7.6.2p1).
ParameterType derive_parameter_type(QualifiedType base, std::span<const DeclaratorChunk> chunks, CompileContext &ctx);

} // namespace pepp::tc::c
