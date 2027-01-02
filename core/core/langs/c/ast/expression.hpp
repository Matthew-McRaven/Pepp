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
#include <string_view>
#include <variant>
#include "core/integers.h"
#include "core/langs/c/ast/specifiers.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/floating_value.hpp"
#include "core/langs/c/types/type_table.hpp"
#include "core/langs/expr/operators.hpp"

namespace pepp::tc::c {

struct IntegerConstant {
  // The constant's bit pattern. Bits above the width of the expression's type are zero.
  u64 value;
};

// A use of an enumeration constant (C23 6.4.4.3p2).
struct EnumerationConstant {
  IdentID name;
  // The value's bit pattern. Bits above the width of the expression's type are zero.
  u64 value;
};

// A floating constant (C23 6.4.4.2).
struct FloatingConstant {
  // The value rounded to the format of the expression's type. A binary32 value widens exactly.
  double value;
};

// The predefined constant nullptr, of type nullptr_t (C23 6.4.4.5p4, 7.21.2p2).
struct NullptrConstant {};

// The concatenation of adjacent string literals (C23 6.4.5p5, p6).
struct StringLiteral {
  // The code units in target byte order, then a zero code unit as terminator. Embedded zero code units are allowed.
  // Owned by the long arena.
  std::string_view bytes;
  // The type of a code unit (C23 6.4.5p6). An initializer may give the array an element type other than this one.
  TypeRef unit;
};

// A run of bytes from an #embed resource in a braced initializer, standing for one int constant per byte (C23
// 6.10.3.1p6, p7).
struct EmbedExpression {
  // Owned by the compile context's source file table.
  std::string_view bytes;
};

struct Expression;
struct InitializerList;

// An expression converted to the initialized object's type, or a list (C23 6.7.10p1). A braced scalar is only its
// expression. For an array, the expression is a string literal with the initialized type (C23 6.7.10p15, p16). Its
// bytes may hold a terminating null past the bound. For a structure or union, the expression has a type compatible with
// the initialized type (C23 6.7.10p14), and is a constant expression if the object is static or 'constexpr' (C23
// 6.7.10p5).
using Initializer = std::variant<Expression, InitializerList>;

// An identifier primary expression that designates an object or function (C23 6.5.1).
struct IdentifierReference {
  IdentID name;
  EntityID entity;
  // Static for a function.
  StorageDuration duration;
  // Null unless the object is 'constexpr' with an accepted initializer. Otherwise a constant expression of the object's
  // type for an arithmetic object, or the checked initializer for an array, structure, union, pointer or nullptr_t
  // object (C23 6.6p7). An empty list holds zero (C23 6.7.10p11). Owned by the long arena.
  const Initializer *named_constant;
  // True for a function that never returns (C23 6.7.4p8).
  bool is_noreturn = false;
};

// A compound literal, an lvalue for the unnamed object it provides (C23 6.5.2.5p5, p6). An array of unknown size takes
// its bound from the initializer.
struct CompoundLiteral {
  // Never null. Owned by the long arena.
  const Initializer *initializer;
  EntityID entity;
  // Thread for 'thread_local', Static for 'static' or file scope, otherwise Automatic (C23 6.5.2.5p4, p5).
  StorageDuration duration;
  // The storage-class specifier written in the type name (C23 6.5.2.5p1).
  StorageClass storage;
  // The strictest alignment in bytes, or 0 if no alignment specifier applies (C23 6.7.5p7).
  u32 alignment;
  // Null unless the literal is 'constexpr'. Otherwise a constant expression of the literal's type for an arithmetic
  // literal, or the checked initializer for an array, structure, union, pointer or nullptr_t literal (C23 6.6p6). Owned
  // by the long arena.
  const Initializer *named_constant;
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
};

// A binary operation (C23 6.5.5 to 6.5.14).
struct BinaryExpression {
  expr::BinaryOp op;
  // The operands in source order. Never null. Owned by the long arena.
  const Expression *lhs;
  const Expression *rhs;
};

// A unary arithmetic or logical operation (C23 6.5.3.3).
struct UnaryExpression {
  expr::UnaryOp op;
  // Never null. Owned by the long arena.
  const Expression *operand;
};

// The address of an object or function, which has the type of a pointer to its operand (C23 6.5.3.2p3).
struct AddressOfExpression {
  // Never null. Owned by the long arena.
  const Expression *operand;
};

// Indirection through a pointer, which yields the object or function it points to (C23 6.5.3.2p4).
struct IndirectionExpression {
  // The pointer value, after lvalue conversion and decay. Never null. Owned by the long arena.
  const Expression *operand;
};

// A member access, which has the qualifiers of its operand and is an lvalue if its operand is one (C23 6.5.2.3p3). The
// operand of 'E1->m' is '*E1' (C23 6.5.2.3p4). A name inside anonymous members becomes one access per anonymous member
// and one for the name.
struct MemberAccessExpression {
  // The structure or union, without lvalue conversion. Never null. Owned by the long arena.
  const Expression *operand;
  // A member of the operand's type. Never null. Owned by the long arena.
  const Member *member;
};

// A simple or compound assignment, which has the unqualified type of its left operand (C23 6.5.16p3).
struct AssignmentExpression {
  // The operator applied by a compound assignment, or empty for '='.
  std::optional<expr::BinaryOp> op;
  // The modifiable lvalue assigned to, evaluated once by a compound assignment. Never null. Owned by the long arena.
  const Expression *target;
  // The right operand, converted to the unqualified type of the left operand for '=' or to the right operand type of
  // the operator otherwise. Never null. Owned by the long arena.
  const Expression *value;
  // The left operand type of a compound assignment's operator (C23 6.5.16.2p4). Empty for '='.
  TypeRef computation_lhs;
  // The result type of a compound assignment's operator. The assignment converts the result to the unqualified type of
  // the left operand. Empty for '='.
  TypeRef computation_result;
};

// The prefix and postfix increment and decrement operators (C23 6.5.2.4, 6.5.3.1).
enum class IncrementOp : u8 { PrefixIncrement, PrefixDecrement, PostfixIncrement, PostfixDecrement };

// Returns Add for an increment and Subtract for a decrement.
constexpr expr::BinaryOp binary_op(IncrementOp op) noexcept {
  return op == IncrementOp::PrefixIncrement || op == IncrementOp::PostfixIncrement ? expr::BinaryOp::Add
                                                                                   : expr::BinaryOp::Subtract;
}

// A prefix or postfix '++' or '--', which has the unqualified type of its operand (C23 6.5.16p3,
// 6.5.2.4p2, 6.5.3.1p2). It updates the operand as '+= 1' or '-= 1' does.
struct IncrementExpression {
  IncrementOp op;
  // The modifiable lvalue updated by the increment. Never null. Owned by the long arena.
  const Expression *operand;
  // The left operand type of the equivalent '+=' or '-=' (C23 6.5.16.2p4).
  TypeRef computation_lhs;
  // The result type of the equivalent operator. The increment converts the result to the unqualified type of the
  // operand.
  TypeRef computation_result;
};

enum class SizeofAlignofOp : u8 { Sizeof, Alignof };

// A 'sizeof' or 'alignof' expression, which has type size_t (C23 6.5.3.4p5).
struct SizeofAlignofExpression {
  SizeofAlignofOp op;
  // The type being measured, either written as a type name or taken from the operand expression.
  QualifiedType operand_type;
  // The operand of 'sizeof', or null for a type name. Evaluated only if its type is a variable length array type (C23
  // 6.5.3.4p2). Owned by the long arena.
  const Expression *operand;
  // The size or alignment in bytes. Unset for the size of a variable length array.
  std::optional<u64> value;
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
};

// A comma operation, which has the type and value of its right operand (C23 6.5.17p2).
struct CommaExpression {
  // The operands in source order. A chain nests in lhs. The right operand is lvalue-converted, and the left is as
  // written. Never null. Owned by the long arena.
  const Expression *lhs;
  const Expression *rhs;
};

// A conditional operation (C23 6.5.15).
struct ConditionalExpression {
  // The operands in source order. Never null. Owned by the long arena.
  const Expression *condition;
  const Expression *when_true;
  const Expression *when_false;
};

// A parenthesized expression, which has the type, value and semantics of its inner expression (C23 6.5.1p5).
struct ParenthesizedExpression {
  // Never null. Owned by the long arena.
  const Expression *inner;
};

// A generic selection, which is equivalent to its result expression (C23 6.5.1.1p4).
struct GenericSelectionExpression {
  // The expression of the association whose type is compatible with the type of the controlling expression, otherwise
  // of the default association (C23 6.5.1.1p3). The tree drops the expressions of the other associations. Never null.
  // Owned by the long arena.
  const Expression *result;
};

// A function call, which has the called function's result type (C23 6.5.2.2p5).
struct CallExpression {
  // The callee as an rvalue, a pointer to function. Never null. Owned by the long arena.
  const Expression *callee;
  // The arguments in source order, each converted to its parameter type, or by the default argument promotions if it
  // has no parameter (C23 6.5.2.2p6). Never null. Owned by the long arena.
  std::span<const Expression *const> arguments;
};

// A va_start expression, which has type void (C23 7.16.1.4p1).
struct VaStartExpression {
  // The va_list lvalue to initialize. Never null. Owned by the long arena.
  const Expression *list;
};

// A va_arg expression, which has the type written as its second argument (C23 7.16.1.1p2).
struct VaArgExpression {
  // The va_list lvalue to read and advance. Never null. Owned by the long arena.
  const Expression *list;
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
};

// A va_end expression, which has type void (C23 7.16.1.3p1).
struct VaEndExpression {
  // The va_list lvalue. Never null. Owned by the long arena.
  const Expression *list;
};

// A va_copy expression, which has type void (C23 7.16.1.2p1).
struct VaCopyExpression {
  // The va_list lvalue to initialize. Never null. Owned by the long arena.
  const Expression *destination;
  // The va_list value. Never null. Owned by the long arena.
  const Expression *source;
};

// An implicit conversion comes from an operator or assignment (C23 6.3), an explicit conversion from a cast
// (C23 6.5.4), and a decay from an array or function designator operand (C23 6.3.2.1p3, p4).
enum class ConversionKind : u8 { Implicit, Explicit, Decay };

// An operand converted to the type of the expression holding this node. Converting a non-array lvalue reads its
// object.
struct Conversion {
  // Never null. Owned by the long arena.
  const Expression *operand;
  ConversionKind kind;
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
};

using ExpressionNode =
    std::variant<IntegerConstant, EnumerationConstant, FloatingConstant, NullptrConstant, StringLiteral,
                 EmbedExpression, IdentifierReference, UnaryExpression, ParenthesizedExpression, BinaryExpression,
                 ConditionalExpression, AssignmentExpression, CommaExpression, SizeofAlignofExpression,
                 AddressOfExpression, IndirectionExpression, MemberAccessExpression, CallExpression, VaStartExpression,
                 VaArgExpression, VaEndExpression, VaCopyExpression, IncrementExpression, Conversion,
                 GenericSelectionExpression, CompoundLiteral>;

// An expression is an lvalue if it potentially designates an object (C23 6.3.2.1p1) and a function designator if it
// has function type (C23 6.3.2.1p4). Any other expression is an rvalue.
enum class ValueCategory : u8 { RValue, LValue, FunctionDesignator };

struct Expression {
  QualifiedType type;
  ValueCategory category;
  SourceSite site;
  ExpressionNode node;
};

// Returns the expression inside any parentheses (C23 6.5.1p5) or generic selections (C23 6.5.1.1p4) around it.
inline const Expression &ignore_parens(const Expression &expression) noexcept {
  if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node)) return ignore_parens(*group->inner);
  else if (const auto *selection = std::get_if<GenericSelectionExpression>(&expression.node))
    return ignore_parens(*selection->result);
  else return expression;
}

// Returns one byte of an #embed run as an integer constant (C23 6.10.3.1p6).
inline Expression embedded_byte(const Expression &run, std::size_t index) {
  Expression byte = run;
  byte.node = IntegerConstant{static_cast<u8>(std::get<EmbedExpression>(run.node).bytes[index])};
  return byte;
}

// Returns the bit-field designated by the expression, or null. Looks through parentheses and generic selections.
inline const Member *source_bit_field(const Expression &expression) noexcept {
  const auto *access = std::get_if<MemberAccessExpression>(&ignore_parens(expression).node);
  if (access && access->member->width) return access->member;
  else return nullptr;
}

// Returns true if the expression is a modifiable lvalue (C23 6.3.2.1p1).
inline bool is_modifiable_lvalue(const Expression &expression) noexcept {
  return expression.category == ValueCategory::LValue && !is_array(expression.type.type) &&
         is_complete_object(expression.type.type) && !has_const_element_or_member(expression.type);
}

} // namespace pepp::tc::c
