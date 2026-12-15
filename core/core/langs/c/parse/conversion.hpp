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
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

// Wrap an expression in an implicit conversion to a type, giving an rvalue. Return the expression unchanged if it is
// already an unqualified rvalue of that type. An lvalue operand of the same type reads its object (C23 6.3.2.1p2).
Expression convert_implicitly(const Expression &expression, TypeRef type, CompileContext &ctx);

// Convert an arithmetic value to the unqualified type of an arithmetic object, as simple assignment does (C23
// 6.5.16.1p2, 6.7.10p12). Return any other value unchanged.
Expression convert_for_assignment(const Expression &expression, QualifiedType object, CompileContext &ctx);

} // namespace pepp::tc::c
