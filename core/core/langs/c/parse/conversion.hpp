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
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

// Return an array as a pointer to its first element, and a function designator as a pointer to the function (C23
// 6.3.2.1p3, p4). Both pointers are rvalues. Return any other expression unchanged. Callers skip it for the operand of
// 'sizeof' or unary '&'.
Expression decay(const Expression &expression, CompileContext &ctx);

// Decay an expression, then wrap the result in an implicit conversion to a type, giving an rvalue. Return the result
// unchanged if it is already an unqualified rvalue of that type. Wrapping an lvalue reads its object (C23 6.3.2.1p2).
Expression convert_implicitly(const Expression &expression, TypeRef type, CompileContext &ctx);

// Decay an array or function, then read an lvalue as its unqualified type (C23 6.3.2.1p2 to p4). The result is an
// rvalue. Use it instead of convert_implicitly with the operand's own type, which would wrap a decayed array in a
// conversion back to the array.
Expression convert_to_rvalue(const Expression &expression, CompileContext &ctx);

// Return the expression's type, or its promoted type if it designates a bit-field (C23 6.3.1.1p2).
TypeRef bit_field_promoted_type(const Expression &expression, CompileContext &ctx);

// Convert a decayed null pointer constant to the pointer type of the operand opposite it (C23 6.5.9p6, 6.5.15p7).
// Return any other expression unchanged.
Expression convert_null_pointer(const Expression &decayed, TypeRef other, CompileContext &ctx);

// Convert a value to the unqualified type of an object, as simple assignment does (C23 6.5.16.1p2, 6.7.10p12). A null
// pointer constant converts to a pointer object. Return nullopt if C23 6.5.16.1p1 forbids the conversion.
std::optional<Expression> convert_for_assignment(const Expression &expression, QualifiedType object,
                                                 CompileContext &ctx);

// Returns the value of an integer constant expression (C23 6.6p8), or throws. For an operand that is not evaluated
// (e.g., 'x' in '1 ? 2 : x'), only warns in strict modes, as GCC does with -pedantic.
IntegerValue require_integer_constant(const Expression &expression, CompileContext &ctx);

} // namespace pepp::tc::c
