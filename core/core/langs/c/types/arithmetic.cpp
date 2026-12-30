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

#include "core/langs/c/types/arithmetic.hpp"
#include <compare>
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

struct IntegerOperand {
  IntegerTraits traits;
  TypeRef type;
  StandardIntRank rank;

  u16 value_bits() const noexcept { return static_cast<u16>(traits.width - traits.is_signed); }
};

// Get the width and rank of a standard integer without counting bool padding.
IntegerOperand standard_integer(const BuiltinType *type) noexcept {
  const auto width = static_cast<u16>(type->kind == BuiltinKind::Bool ? 1 : type->spec.size * 8);
  return {{width, type->is_signed_integer}, type, type->rank};
}

// Get the integer conversion properties if the type is integral.
std::optional<IntegerOperand> integer_operand(TypeRef type) noexcept {
  if (const auto *bit_int = get_as<BitIntType>(type))
    return IntegerOperand{{bit_int->width, !bit_int->is_unsigned}, type, StandardIntRank::None};
  else if (const auto *builtin = get_as<BuiltinType>(type); builtin && builtin->rank != StandardIntRank::None)
    return IntegerOperand{standard_integer(builtin).traits, type, builtin->rank};
  // An enumeration has the rank and representation of its underlying type (C23 6.3.1.1p1, 6.7.2.2p2).
  else if (const auto *enumeration = get_as<EnumType>(type); enumeration && enumeration->is_complete())
    return standard_integer(enumeration->underlying_type());
  else return std::nullopt;
}

// Select the real floating type if the operand has one.
const BuiltinType *floating_type(TypeRef type) noexcept {
  if (const auto *builtin = get_as<BuiltinType>(type);
      builtin && builtin->kind >= BuiltinKind::Float && builtin->kind <= BuiltinKind::LongDouble)
    return builtin;
  else return nullptr;
}

// Return true if the integer promotions convert the operand to int or unsigned int (C23 6.3.1.1p2).
bool has_rank_at_most_int(IntegerOperand operand) noexcept {
  return operand.rank != StandardIntRank::None && operand.rank <= StandardIntRank::Int;
}

// Apply the integer promotions (C23 6.3.1.1p2). Callers must pass a bit-field's width in place of its type's.
IntegerOperand promote(IntegerOperand operand, const BuiltinTypes &builtins) noexcept {
  if (!has_rank_at_most_int(operand)) return operand;
  auto promoted = standard_integer(builtins.get(IntKind::Int));
  if (promoted.value_bits() < operand.value_bits()) promoted = standard_integer(builtins.get(IntKind::UInt));
  // An operand of the promoted type keeps its typedef name, unless it is a narrower bit-field.
  return operand.type == promoted.type && operand.traits.width == promoted.traits.width ? operand : promoted;
}

// Standard integers outrank bit-precise integers of the same width (C23 6.3.1.1).
std::strong_ordering compare_rank(IntegerOperand lhs, IntegerOperand rhs) noexcept {
  if (lhs.rank == StandardIntRank::None || rhs.rank == StandardIntRank::None) {
    if (const auto width_order = lhs.traits.width <=> rhs.traits.width; width_order != 0) return width_order;
  }
  return lhs.rank <=> rhs.rank;
}

// Select the unsigned counterpart when the higher-ranked signed type has too few value bits.
const BuiltinType *unsigned_counterpart(StandardIntRank rank, const BuiltinTypes &builtins) noexcept {
  switch (rank) {
  case StandardIntRank::Int: return builtins.get(IntKind::UInt);
  case StandardIntRank::Long: return builtins.get(IntKind::ULong);
  case StandardIntRank::LongLong: return builtins.get(IntKind::ULLong);
  // A signed bit-precise type with higher rank has a wider width and can represent the unsigned range.
  default: PEPP_UNREACHABLE();
  }
}

// Apply the signedness and rank rules of C23 6.3.1.8 to promoted integers.
TypeRef common_integer_type(IntegerOperand lhs, IntegerOperand rhs, const BuiltinTypes &builtins) noexcept {
  const auto &signed_operand = lhs.traits.is_signed ? lhs : rhs;
  const auto &unsigned_operand = lhs.traits.is_signed ? rhs : lhs;

  if (lhs.type == rhs.type) return lhs.traits.is_signed ? rhs.type : lhs.type;
  else if (lhs.traits.is_signed == rhs.traits.is_signed) return compare_rank(lhs, rhs) >= 0 ? lhs.type : rhs.type;
  else if (compare_rank(unsigned_operand, signed_operand) >= 0) return unsigned_operand.type;
  else if (signed_operand.value_bits() >= unsigned_operand.value_bits()) return signed_operand.type;
  else return unsigned_counterpart(signed_operand.rank, builtins);
}

// Returns the type a pointer points to, moving the qualifiers of an array's element to the array. C23 6.2.5p31 always
// qualifies both alike, but earlier standards qualify only the element.
QualifiedType qualified_pointee(TypeRef pointer, TypeTable &types) {
  const QualifiedType pointee = *pointee_of(pointer);
  if (!is_array(pointee.type) || types.options().std < LangStandard::C23) return pointee;
  else return {types.unqualified(pointee).type, strip_array_types(pointee).qualifiers};
}

bool points_to_complete_object(TypeRef type) noexcept {
  const auto *pointee = pointee_of(type);
  return pointee && is_complete_object(pointee->type);
}

// Returns true if both operands point to compatible complete object types, ignoring qualifiers (C23 6.5.6p3).
bool are_subtractable(TypeRef lhs, TypeRef rhs, TypeTable &types, const BuiltinTypes &builtins) {
  if (!points_to_complete_object(lhs) || !points_to_complete_object(rhs)) return false;
  return are_compatible(qualified_pointee(lhs, types).type, qualified_pointee(rhs, types).type, types, builtins);
}

// Returns the converted operand types and result type of '+' or '-' with a pointer operand, or an empty result for any
// other operand types. '+' takes an integer on either side and '-' only on the right (C23 6.5.6p2, p3). The integer
// promotes and the result has the pointer type (C23 6.5.6p9). '-' also takes two pointers and yields ptrdiff_t (C23
// 6.5.6p10).
std::optional<BinaryOperandTypes> pointer_additive_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeTable &types,
                                                         const BuiltinTypes &builtins) {
  using enum expr::BinaryOp;
  const auto promoted_lhs = integer_promotion(lhs, builtins);
  const auto promoted_rhs = integer_promotion(rhs, builtins);
  // A pointer operand of '+' or '-' must point to a complete object type (C23 6.5.6p2, p3).
  if ((op == Add || op == Subtract) && points_to_complete_object(lhs) && promoted_rhs)
    return BinaryOperandTypes{lhs, *promoted_rhs, lhs};
  else if (op == Add && promoted_lhs && points_to_complete_object(rhs))
    return BinaryOperandTypes{*promoted_lhs, rhs, rhs};
  else if (op == Subtract && are_subtractable(lhs, rhs, types, builtins))
    return BinaryOperandTypes{lhs, rhs, TypeRef{builtins.ptrdiff_type()}};
  else return std::nullopt;
}

// Returns true if one type points to void and the other to an object type, which includes void (C23 6.5.9p2,
// 6.5.15p3, 6.5.16.1p1).
bool points_to_void_and_object(TypeRef lhs, TypeRef rhs) noexcept {
  return (is_void_pointer(lhs) && is_object_pointer(rhs)) || (is_void_pointer(rhs) && is_object_pointer(lhs));
}

// Returns the converted operand types and the result type (int) of a relational or equality operator with a pointer or
// nullptr_t operand, or an empty result if its constraints (C23 6.5.8p2, 6.5.9p2) reject the operands.
std::optional<BinaryOperandTypes> pointer_comparison_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs,
                                                           TypeTable &types, const BuiltinTypes &builtins) {
  const TypeRef result{builtins.get(IntKind::Int)};
  const bool is_equality = expr::is_equality_op(op);
  // '==' and '!=' take two nullptr_t operands (C23 6.5.9p2).
  if (is_equality && is_nullptr_t(lhs) && is_nullptr_t(rhs)) return BinaryOperandTypes{lhs, rhs, result};
  else if (!is_pointer(lhs) || !is_pointer(rhs)) return std::nullopt;
  const TypeRef lhs_pointee = qualified_pointee(lhs, types).type;
  const TypeRef rhs_pointee = qualified_pointee(rhs, types).type;
  // Accept compatible pointees, except function types for a relational operator (C23 6.5.8p2, 6.5.9p2).
  if (are_compatible(lhs_pointee, rhs_pointee, types, builtins) && (is_equality || !is_function(lhs_pointee)))
    return BinaryOperandTypes{lhs, rhs, result};
  // For '==' and '!=', convert an object pointer to the type of the void pointer opposite it (C23 6.5.9p2, p6).
  else if (is_equality && points_to_void_and_object(lhs, rhs)) {
    const TypeRef void_pointer = is_void_pointer(lhs) ? lhs : rhs;
    return BinaryOperandTypes{void_pointer, void_pointer, result};
  } else return std::nullopt;
}

// Returns void if one pointer points to void and the other to an object type, otherwise the composite type of the
// pointees, or nullopt if they are incompatible (C23 6.5.15p3, p7). Both arguments must be pointers.
std::optional<TypeRef> conditional_pointee(TypeRef when_true, TypeRef when_false, TypeTable &types,
                                           const BuiltinTypes &builtins) {
  const auto true_pointee = qualified_pointee(when_true, types).type;
  const auto false_pointee = qualified_pointee(when_false, types).type;
  if (points_to_void_and_object(when_true, when_false)) return is_void(true_pointee) ? true_pointee : false_pointee;
  else if (const auto composite = composite_type({true_pointee, {}}, {false_pointee, {}}, types, builtins))
    return composite->type;
  else return std::nullopt;
}

// For a pointer opposite a nullptr_t operand, returns the pointer type. For two pointers, returns a pointer to the
// composite of the pointee types, or to void, with the qualifiers of both pointees (C23 6.5.15p7). Returns nullopt for
// other operands, and for incompatible pointees unless one is void and the other an object type.
std::optional<TypeRef> conditional_pointer_type(TypeRef when_true, TypeRef when_false, TypeTable &types,
                                                const BuiltinTypes &builtins) {
  if (is_pointer(when_true) && is_nullptr_t(when_false)) return when_true;
  else if (is_pointer(when_false) && is_nullptr_t(when_true)) return when_false;
  else if (!is_pointer(when_true) || !is_pointer(when_false)) return std::nullopt;
  // pointer_to() below would drop the typedef name of the pointer type.
  else if (when_true.address() == when_false.address()) return when_true;
  const auto pointee = conditional_pointee(when_true, when_false, types, builtins);
  if (!pointee) return std::nullopt;
  const auto qualified = types.qualify({*pointee, qualified_pointee(when_true, types).qualifiers},
                                       qualified_pointee(when_false, types).qualifiers);
  if (!qualified) return std::nullopt;
  else return TypeRef{types.pointer_to(*qualified)};
}

// Returns true if nullptr_t converts to the target type by a cast or assignment (C23 6.3.2.4p2, 6.5.4p4, 6.5.16.1p1).
bool can_convert_nullptr_t(TypeRef target) noexcept {
  return is_nullptr_t(target) || is_pointer(target) || is_bool(target);
}

// Returns true if the target points to a type with every qualifier of the source's pointee, and both point to
// compatible types or to void and an object type (C23 6.5.16.1p1). Both arguments must be pointers.
bool can_assign_pointer(TypeRef target, TypeRef source, TypeTable &types, const BuiltinTypes &builtins) {
  const auto target_pointee = qualified_pointee(target, types);
  const auto source_pointee = qualified_pointee(source, types);
  return target_pointee.qualifiers.includes(source_pointee.qualifiers) &&
         (points_to_void_and_object(target, source) ||
          are_compatible(target_pointee.type, source_pointee.type, types, builtins));
}

// Returns the converted operand types and result type of a binary operator with a pointer or nullptr_t operand, or an
// empty result if the operator rejects the operand types. Only '+', '-', the comparisons, '&&' and '||' accept a
// pointer, and only '==', '!=', '&&' and '||' accept nullptr_t.
std::optional<BinaryOperandTypes> pointer_operand_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeTable &types,
                                                        const BuiltinTypes &builtins) {
  using enum expr::BinaryOp;
  switch (op) {
  case Add: [[fallthrough]];
  case Subtract: return pointer_additive_types(op, lhs, rhs, types, builtins);
  case Less: [[fallthrough]];
  case LessEqual: [[fallthrough]];
  case Greater: [[fallthrough]];
  case GreaterEqual: [[fallthrough]];
  case Equal: [[fallthrough]];
  case NotEqual: return pointer_comparison_types(op, lhs, rhs, types, builtins);
  case LogicalAnd: [[fallthrough]];
  case LogicalOr:
    // '&&' and '||' take any scalar operands (C23 6.5.13p2, 6.5.14p2).
    if (is_scalar(lhs) && is_scalar(rhs)) return BinaryOperandTypes{lhs, rhs, TypeRef{builtins.get(IntKind::Int)}};
    else return std::nullopt;
  case Multiply: [[fallthrough]];
  case Divide: [[fallthrough]];
  case Modulo: [[fallthrough]];
  case BitAnd: [[fallthrough]];
  case BitXor: [[fallthrough]];
  case BitOr: [[fallthrough]];
  case ShiftLeft: [[fallthrough]];
  case ShiftRight: return std::nullopt;
  }
  PEPP_UNREACHABLE();
}

} // namespace

std::optional<TypeRef> integer_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept {
  if (const auto operand = integer_operand(type); !operand) return std::nullopt;
  else return promote(*operand, builtins).type;
}

TypeRef bit_field_promotion(TypeRef type, u16 width, const BuiltinTypes &builtins) noexcept {
  const auto operand = integer_operand(type);
  if (!operand) return type;
  const auto int_type = standard_integer(builtins.get(IntKind::Int));
  // C23 6.3.1.1p2 promotes no bit-field of type long or long long. GCC and Clang promote one no wider than int.
  const bool is_promoted = operand->rank != StandardIntRank::None && width <= int_type.traits.width;
  const auto rank = is_promoted ? StandardIntRank::Int : operand->rank;
  return promote({{width, operand->traits.is_signed}, operand->type, rank}, builtins).type;
}

TypeRef default_argument_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept {
  if (const auto promoted = integer_promotion(type, builtins)) return *promoted;
  else if (is_builtin(type, BuiltinKind::Float)) return TypeRef{builtins.get(BuiltinKind::Double)};
  else return type;
}

std::optional<TypeRef> common_real_type(TypeRef lhs, TypeRef rhs, const BuiltinTypes &builtins) noexcept {
  const auto lhs_integer = integer_operand(lhs);
  const auto rhs_integer = integer_operand(rhs);
  const auto *lhs_float = floating_type(lhs);
  const auto *rhs_float = floating_type(rhs);
  if ((!lhs_integer && !lhs_float) || (!rhs_integer && !rhs_float)) return std::nullopt;
  // C23 6.7.8p3 makes a typedef name a synonym for its type, so any name is valid. Choose GCC's.
  else if (lhs.address() == rhs.address()) return lhs_float ? lhs : promote(*lhs_integer, builtins).type;
  else if (lhs_float && lhs_float == rhs_float) return lhs.canonical();
  else if (lhs_float && (!rhs_float || lhs_float->kind > rhs_float->kind)) return lhs;
  else if (rhs_float) return rhs;
  const auto promoted_lhs = promote(*lhs_integer, builtins), promoted_rhs = promote(*rhs_integer, builtins);
  const TypeRef common = common_integer_type(promoted_lhs, promoted_rhs, builtins);
  // If the operands are equally wide, a long, long long or _BitInt result has no name.
  const bool is_same_width = promoted_lhs.traits.width == promoted_rhs.traits.width;
  return is_same_width && !has_rank_at_most_int(common) ? common.canonical() : common;
}

std::optional<IntegerTraits> integer_traits(TypeRef type) noexcept {
  if (const auto operand = integer_operand(type)) return operand->traits;
  else return std::nullopt;
}

bool is_integer(TypeRef type) noexcept { return integer_operand(type).has_value(); }

bool has_rank_at_most_int(TypeRef type) noexcept {
  const auto operand = integer_operand(type);
  return operand && has_rank_at_most_int(*operand);
}

bool is_arithmetic(TypeRef type) noexcept { return is_integer(type) || floating_type(type); }

bool is_scalar(TypeRef type) noexcept { return is_arithmetic(type) || is_pointer(type) || is_nullptr_t(type); }

std::optional<UnaryOperandTypes> unary_operand_types(expr::UnaryOp op, TypeRef operand,
                                                     const BuiltinTypes &builtins) noexcept {
  using enum expr::UnaryOp;
  const auto promoted = integer_promotion(operand, builtins);
  switch (op) {
  case Plus: [[fallthrough]];
  case Minus:
    if (promoted) return UnaryOperandTypes{*promoted, *promoted};
    else if (floating_type(operand)) return UnaryOperandTypes{operand, operand};
    else return std::nullopt;
  case BitNot:
    if (promoted) return UnaryOperandTypes{*promoted, *promoted};
    else return std::nullopt;
  case LogicalNot:
    if (is_scalar(operand)) return UnaryOperandTypes{operand, TypeRef{builtins.get(IntKind::Int)}};
    else return std::nullopt;
  }
  PEPP_UNREACHABLE();
}

std::optional<BinaryOperandTypes> binary_operand_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs, TypeTable &types,
                                                       const BuiltinTypes &builtins) {
  using enum expr::BinaryOp;
  if (is_pointer(lhs) || is_pointer(rhs) || is_nullptr_t(lhs) || is_nullptr_t(rhs))
    return pointer_operand_types(op, lhs, rhs, types, builtins);
  // '*', '/', '%', '+', '-', '&', '^', '|' and the comparisons convert both operands to their common real type
  // (C23 6.5.5p4, 6.5.6p5, 6.5.8p4, 6.5.9p5, 6.5.10p3 to 6.5.12p3). All but the comparisons also yield that type (C23
  // 6.3.1.8p1).
  const auto common = common_real_type(lhs, rhs, builtins);
  if (!common) return std::nullopt;
  const bool are_integers = is_integer(lhs) && is_integer(rhs);
  switch (op) {
  case Multiply: [[fallthrough]];
  case Divide: [[fallthrough]];
  case Add: [[fallthrough]];
  case Subtract: return BinaryOperandTypes{*common, *common, *common};
  case Modulo: [[fallthrough]];
  case BitAnd: [[fallthrough]];
  case BitXor: [[fallthrough]];
  case BitOr:
    // '%', '&', '^' and '|' reject floating operands (C23 6.5.5p2, 6.5.10p2 to 6.5.12p2).
    if (are_integers) return BinaryOperandTypes{*common, *common, *common};
    else return std::nullopt;
  case ShiftLeft: [[fallthrough]];
  case ShiftRight: {
    // A shift takes integers, promotes each and yields the promoted left operand (C23 6.5.7p2, p3).
    const auto promoted_lhs = integer_promotion(lhs, builtins);
    const auto promoted_rhs = integer_promotion(rhs, builtins);
    if (promoted_lhs && promoted_rhs) return BinaryOperandTypes{*promoted_lhs, *promoted_rhs, *promoted_lhs};
    else return std::nullopt;
  }
  // A comparison yields int (C23 6.5.8p7, 6.5.9p4).
  case Less: [[fallthrough]];
  case LessEqual: [[fallthrough]];
  case Greater: [[fallthrough]];
  case GreaterEqual: [[fallthrough]];
  case Equal: [[fallthrough]];
  case NotEqual: return BinaryOperandTypes{*common, *common, TypeRef{builtins.get(IntKind::Int)}};
  // A logical operator yields int (C23 6.5.13p3, 6.5.14p3). It converts neither operand.
  case LogicalAnd: [[fallthrough]];
  case LogicalOr: return BinaryOperandTypes{lhs, rhs, TypeRef{builtins.get(IntKind::Int)}};
  }
  PEPP_UNREACHABLE();
}

std::optional<BinaryOperandTypes> compound_assignment_types(expr::BinaryOp op, TypeRef lhs, TypeRef rhs,
                                                            TypeTable &types, const BuiltinTypes &builtins) {
  const auto operand_types = binary_operand_types(op, lhs, rhs, types, builtins);
  if (!operand_types) return std::nullopt;
  else if (is_pointer(lhs))
    return operand_types->result == lhs ? operand_types : std::nullopt;
  else if (is_arithmetic(lhs) && is_arithmetic(rhs)) return operand_types;
  else return std::nullopt;
}

bool can_assign(TypeRef target, TypeRef source, TypeTable &types, const BuiltinTypes &builtins) {
  if (is_pointer(target) && is_pointer(source)) return can_assign_pointer(target, source, types, builtins);
  // Of the non-pointer types, a pointer converts only to _Bool (C23 6.5.16.1p1).
  else if (is_pointer(source)) return is_bool(target);
  // nullptr_t converts to itself, a pointer or _Bool (C23 6.5.16.1p1).
  else if (is_nullptr_t(source)) return can_convert_nullptr_t(target);
  // Only a source of compatible type converts to a structure or union (C23 6.5.16.1p1).
  else if (is_record(target)) return are_compatible(target, source, types, builtins);
  // Otherwise only an arithmetic source converts, and only to an arithmetic target (C23 6.5.16.1p1).
  else return is_arithmetic(target) && is_arithmetic(source);
}

bool can_cast(TypeRef target, TypeRef operand) noexcept {
  // Any operand converts to void, and an arithmetic operand to an arithmetic target (C23 6.5.4p2).
  if (is_void(target) || (is_arithmetic(target) && is_arithmetic(operand))) return true;
  // Otherwise nullptr_t converts only to _Bool, a pointer or itself (C23 6.5.4p4, 6.3.2.4p2).
  else if (is_nullptr_t(operand)) return can_convert_nullptr_t(target);
  // A pointer or integer operand converts to a pointer, and a floating operand never does (C23 6.3.2.3p5 to p7,
  // 6.5.4p4).
  else if (is_pointer(target)) return is_pointer(operand) || is_integer(operand);
  // A pointer converts to an integer and never to a floating type (C23 6.3.2.3p6, 6.5.4p4).
  else if (is_pointer(operand)) return is_integer(target);
  // Reject every remaining pair, including a cast to nullptr_t from another type (C23 6.5.4p4).
  else return false;
}

std::expected<TypeRef, ConditionalError> conditional_result_type(TypeRef condition, TypeRef when_true,
                                                                 TypeRef when_false, TypeTable &types,
                                                                 const BuiltinTypes &builtins) {
  // Equal types written differently give a result without a typedef name, as in GCC.
  const bool differ_as_written = when_true == when_false && when_true.address() != when_false.address();
  // The condition must have scalar type (C23 6.5.15p2).
  if (!is_scalar(condition)) return std::unexpected(ConditionalError::Condition);
  // Arithmetic operands take their common real type (C23 6.5.15p6).
  else if (const auto common = common_real_type(when_true, when_false, builtins))
    return differ_as_written ? common->canonical() : *common;
  else if (const auto pointer = conditional_pointer_type(when_true, when_false, types, builtins)) return *pointer;
  // A record, void or nullptr_t result has the type of both operands (C23 6.5.15p6, p7).
  else if (when_true == when_false) return differ_as_written ? when_true.canonical() : when_true;
  else return std::unexpected(ConditionalError::Operands);
}

} // namespace pepp::tc::c
