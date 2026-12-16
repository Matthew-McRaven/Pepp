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

#include <expected>
#include <span>
#include "core/langs/c/parse/declarator.hpp"

namespace pepp::tc::c {

// Returns the type derived from a base type by declarator operations (C23 6.7.6.1p1, 6.7.6.2p3, 6.7.6.3p4). Rejects
// 'static' and qualifiers in every array's brackets (C23 6.7.6.2p1).
std::expected<QualifiedType, ParseError>
derive_type(QualifiedType base, std::span<const DeclaratorOperation> operations, CompileContext &ctx);

// Returns the type of a parameter after the adjustment of C23 6.7.6.3p6-7, with the outermost array's qualifiers on the
// resulting pointer. Rejects 'static' or qualifiers in any other array (C23 6.7.6.2p1).
std::expected<QualifiedType, ParseError>
derive_parameter_type(QualifiedType base, std::span<const DeclaratorOperation> operations, CompileContext &ctx);

} // namespace pepp::tc::c
