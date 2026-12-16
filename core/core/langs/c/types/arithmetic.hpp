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
#include "core/langs/c/types/type_info.hpp"
#include "core/langs/expr/ir.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Return the promoted type of a non-bit-field integer operand, or an empty result for other types.
std::optional<TypeRef> integer_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Return the integer promotion of a type, or double for float, as the default argument promotions do (C23 6.5.2.2p6).
// Return any other type unchanged.
TypeRef default_argument_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Return the common type of two arithmetic operands, or an empty result for invalid operands.
std::optional<TypeRef> usual_arithmetic_type(TypeRef lhs, TypeRef rhs, const BuiltinTypes &builtins) noexcept;

// The representation of an integer type.
struct IntegerTraits {
  // For a signed type, the width includes the sign bit. For _Bool, the width is 1.
  u16 width;
  bool is_signed;
};

// Return the width and signedness of an integer type, or an empty result for other types.
std::optional<IntegerTraits> integer_traits(TypeRef type) noexcept;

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

// Return the converted operand types and result type of a binary operator, or an empty result if the operator rejects
// the operand types. A shift promotes each operand and yields the promoted left operand (C23 6.5.7p3). A logical
// operator converts nothing and yields int (C23 6.5.13p3, 6.5.14p3). Any other operator converts both operands to their
// usual arithmetic type (C23 6.5.5p4, 6.5.6p5, 6.5.8p4, 6.5.9p5, 6.5.10p3 to 6.5.12p3). A comparison yields int (C23
// 6.5.8p7, 6.5.9p4), and the rest yield that type. The operators % & ^ | << >> reject floating operands (C23 6.5.5p2,
// 6.5.7p2, 6.5.10p2 to 6.5.12p2). '+' also takes a pointer to a complete object type with an integer on either side,
// and '-' takes the integer only on the right. Each yields the pointer type (C23 6.5.6p2, p3, p9). '-' also takes two
// pointers to complete object types that are compatible once qualifiers are dropped, and yields ptrdiff_t (C23 6.5.6p3,
// p10). A comparison takes two pointers to compatible types, or to void and an object type for equality (C23 6.5.8p2,
// 6.5.9p2, p6). '==' and '!=' also take two nullptr_t operands (C23 6.5.9p2). '&&' and '||' take any scalar operands
// (C23 6.5.13p2, 6.5.14p2). Callers must first decay arrays and functions and convert a null pointer constant opposite
// a pointer to that pointer's type. This function rejects a nullptr_t operand with a null pointer constant of any other
// type, because only the value identifies the constant. Callers must accept that pair.
std::optional<BinaryOperandTypes> binary_operand_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeInfo &types,
                                                       const BuiltinTypes &builtins);

// Return the converted operand types and result type of a compound assignment, or an empty result if the operator
// rejects the operand types. '+=' and '-=' accept a pointer to a complete object type on the left with an integer on
// the right, or arithmetic operands (C23 6.5.16.2p1). Every other operator accepts what its binary operator accepts,
// provided the left operand is arithmetic (C23 6.5.16.2p2).
std::optional<BinaryOperandTypes> compound_assignment_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs,
                                                            TypeInfo &types, const BuiltinTypes &builtins);

// Returns true if the cast constraints (C23 6.5.4p2, p4) allow converting the operand type to the target type. Any
// operand converts to void, and an arithmetic operand converts to an arithmetic target. A pointer operand converts to a
// pointer or integer target, and an integer operand converts to a pointer target (C23 6.3.2.3p5 to p7). A pointer and a
// floating type never convert to each other (C23 6.5.4p4). nullptr_t converts to void, _Bool or a pointer, and no other
// type converts to nullptr_t (p4). nullptr_t also converts to itself (C23 6.3.2.4p2).
bool can_cast(TypeRef target, TypeRef operand) noexcept;

// Returns true if simple assignment may convert a value of the source type to the target type (C23 6.5.16.1p1). The
// target is the unqualified type of the object, and callers must decay an array or function source first. Arithmetic
// types convert to each other, and a pointer converts to _Bool. nullptr_t converts to itself, a pointer or _Bool. No
// other type converts to nullptr_t. A pointer converts to a pointer if the target pointee has every qualifier of the
// source pointee, and the pointees are compatible or one is void and the other an object type. A null pointer constant
// converts to any pointer (C23 6.5.16.1p1), so callers accept one before calling, since that rule depends on the value,
// not the type.
bool can_assign(TypeRef target, TypeRef source, TypeInfo &types, const BuiltinTypes &builtins);

// The part of a conditional operation rejected by its type rule.
enum class ConditionalError : u8 { Condition, Operands };

// Return the result type of a conditional operation, or the part rejected by the type rule. The condition must have
// scalar type (C23 6.5.15p2). The second and third operands must both have arithmetic type, both have void type, both
// have type nullptr_t, both be pointers, or be a pointer and a nullptr_t operand (p3). The result is their usual
// arithmetic type, void, nullptr_t, or a pointer (p6, p7). Two pointer operands must point to compatible types, or to
// void and an object type. Their result points to the composite of the pointee types, or to void, with the qualifiers
// of both pointees. A pointer opposite a nullptr_t operand gives the result its own type. Callers must first decay
// arrays and functions, and convert a null pointer constant to the type of the pointer opposite it.
std::expected<TypeRef, ConditionalError> conditional_result_type(TypeRef condition, TypeRef when_true,
                                                                 TypeRef when_false, TypeInfo &types,
                                                                 const BuiltinTypes &builtins);

} // namespace pepp::tc::c
