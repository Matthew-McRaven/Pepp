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
#include <optional>
#include "core/langs/c/types/type_table.hpp"
#include "core/langs/expr/operators.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Return the promoted type of a non-bit-field integer operand, or an empty result for other types.
std::optional<TypeRef> integer_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Return the integer promotion of a bit-field, given its declared type and its width in bits (C23 6.3.1.1p2). Return a
// non-integer type unchanged.
TypeRef bit_field_promotion(TypeRef type, u16 width, const BuiltinTypes &builtins) noexcept;

// Return the integer promotion of a type, or double for float, as the default argument promotions do (C23 6.5.2.2p6).
// Return any other type unchanged.
TypeRef default_argument_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Returns the common real type of two arithmetic operands (C23 6.3.1.8p1), or nullopt if either is not arithmetic.
std::optional<TypeRef> common_real_type(TypeRef lhs, TypeRef rhs, const BuiltinTypes &builtins) noexcept;

// The representation of an integer type.
struct IntegerTraits {
  // For a signed type, the width includes the sign bit. For _Bool, the width is 1.
  u16 width;
  bool is_signed;
};

// Return the width and signedness of an integer type, or an empty result for other types.
std::optional<IntegerTraits> integer_traits(TypeRef type) noexcept;

bool is_integer(TypeRef type) noexcept;

// Return true if the type is an integer, other than a bit-precise integer, that the integer promotions convert to int
// or unsigned int (C23 6.3.1.1p2).
bool has_rank_at_most_int(TypeRef type) noexcept;

// Return true if the type is an integer or real floating type.
bool is_arithmetic(TypeRef type) noexcept;

// Return true if the type is arithmetic, a pointer or nullptr_t (C23 6.2.5p26).
bool is_scalar(TypeRef type) noexcept;

// The converted operand type and the result type of a unary operator.
struct UnaryOperandTypes {
  TypeRef operand;
  TypeRef result;
};

// Return the type the operand converts to and the type of the result, or nullopt if the operator rejects the operand.
// '+' and '-' accept an arithmetic operand (C23 6.5.3.3p1) and promote an integer (p2, p3). '~' accepts only an integer
// (p1, p4). '!' accepts a scalar operand without converting it and yields int (p1, p5).
std::optional<UnaryOperandTypes> unary_operand_types(expr::UnaryOp op, TypeRef operand,
                                                     const BuiltinTypes &builtins) noexcept;

// The converted operand types and the result type of a binary operator.
struct BinaryOperandTypes {
  TypeRef lhs;
  TypeRef rhs;
  TypeRef result;
};

// Return the converted operand types and result type of a binary operator, or an empty result if its constraints (C23
// 6.5.5 to 6.5.14) reject the operands. Callers must first decay arrays and functions. Callers must also convert a null
// pointer constant opposite a pointer to that pointer's type. For '==' and '!=', callers must accept a nullptr_t
// operand opposite a null pointer constant of another type, which this function rejects because only the value
// identifies the constant.
std::optional<BinaryOperandTypes> binary_operand_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeTable &types,
                                                       const BuiltinTypes &builtins);

// Return the converted operand types and result type of a compound assignment, or an empty result if the operator
// rejects the operand types. '+=' and '-=' accept a pointer to a complete object type on the left with an integer on
// the right, or arithmetic operands (C23 6.5.16.2p1). Every other operator accepts what its binary operator accepts,
// provided the left operand is arithmetic (C23 6.5.16.2p2).
std::optional<BinaryOperandTypes> compound_assignment_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs,
                                                            TypeTable &types, const BuiltinTypes &builtins);

// Returns true if the cast constraints (C23 6.5.4) allow converting the operand type to the target type.
bool can_cast(TypeRef target, TypeRef operand) noexcept;

// Returns true if simple assignment may convert the source type to the target, the unqualified type of an object (C23
// 6.5.16.1p1). Callers must first decay an array or function source. Callers must accept a null pointer constant for
// any pointer target before calling, since only a value, not a type, identifies the constant.
bool can_assign(TypeRef target, TypeRef source, TypeTable &types, const BuiltinTypes &builtins);

// The part of a conditional operation rejected by its type rule.
enum class ConditionalError : u8 { Condition, Operands };

// Returns the result type of a conditional operation, or the part rejected by its constraints (C23 6.5.15p2, p3).
// Callers must first decay arrays and functions. Callers must also convert a null pointer constant to the type of the
// pointer opposite it.
std::expected<TypeRef, ConditionalError> conditional_result_type(TypeRef condition, TypeRef when_true,
                                                                 TypeRef when_false, TypeTable &types,
                                                                 const BuiltinTypes &builtins);

} // namespace pepp::tc::c
