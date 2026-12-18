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

#include "core/langs/c/lower/expression.hpp"
#include <algorithm>
#include <array>
#include <variant>
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

namespace {
std::unexpected<Unimplemented> unimplemented(const Expression &expression) {
  return std::unexpected(Unimplemented{expression.site, "this expression"});
}

// Returns the Ref of the sign-extended value. The class of the instruction using the Ref sets its width.
ssa::Ref lower_integer_constant(FunctionState &state, const Expression &expression, const IntegerConstant &constant) {
  return state.builder.get_con({as_signed({constant.value, expression.type.type})});
}

// The IL operations for a C binary operator, chosen by the signedness of the left operand. A Cmp also has a predicate
// for each signedness.
struct BinaryOperation {
  expr::BinaryOp op;
  ssa::Op signed_op;
  ssa::Op unsigned_op;
  ssa::Predicate signed_predicate = ssa::Predicate::None;
  ssa::Predicate unsigned_predicate = ssa::Predicate::None;
};

// The operators of C23 6.5.5 to 6.5.12. Signed '>>' of a negative value is implementation-defined (C23 6.5.7p5), so we
// select Sar, which keeps the sign.
constexpr std::array binary_operations{
    BinaryOperation{expr::BinaryOp::Multiply, ssa::Op::Mul, ssa::Op::Mul},
    BinaryOperation{expr::BinaryOp::Divide, ssa::Op::Div, ssa::Op::Udiv},
    BinaryOperation{expr::BinaryOp::Modulo, ssa::Op::Rem, ssa::Op::Urem},
    BinaryOperation{expr::BinaryOp::Add, ssa::Op::Add, ssa::Op::Add},
    BinaryOperation{expr::BinaryOp::Subtract, ssa::Op::Sub, ssa::Op::Sub},
    BinaryOperation{expr::BinaryOp::ShiftLeft, ssa::Op::Shl, ssa::Op::Shl},
    BinaryOperation{expr::BinaryOp::ShiftRight, ssa::Op::Sar, ssa::Op::Shr},
    BinaryOperation{expr::BinaryOp::Less, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Slt, ssa::Predicate::Ult},
    BinaryOperation{expr::BinaryOp::LessEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sle, ssa::Predicate::Ule},
    BinaryOperation{expr::BinaryOp::Greater, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sgt, ssa::Predicate::Ugt},
    BinaryOperation{
        expr::BinaryOp::GreaterEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sge, ssa::Predicate::Uge},
    BinaryOperation{expr::BinaryOp::Equal, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Eq, ssa::Predicate::Eq},
    BinaryOperation{expr::BinaryOp::NotEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Ne, ssa::Predicate::Ne},
    BinaryOperation{expr::BinaryOp::BitAnd, ssa::Op::And, ssa::Op::And},
    BinaryOperation{expr::BinaryOp::BitXor, ssa::Op::Xor, ssa::Op::Xor},
    BinaryOperation{expr::BinaryOp::BitOr, ssa::Op::Or, ssa::Op::Or},
};

// Returns the Ref of a value truncated to a narrower class.
ssa::Ref place_truncation(FunctionState &state, ssa::Ref value, ssa::ValueClass from, ssa::ValueClass to) {
  const ssa::Ref result = state.builder.new_tmp(to);
  state.builder.place({ssa::Operation{ssa::Op::Trunc, ssa::data_type_of(from)}, to, result, {value}});
  return result;
}

// Returns the Ref of a value extended from the width of a data type to a wider class.
ssa::Ref place_extension(FunctionState &state, ssa::Ref value, ssa::DataType type, ssa::ValueClass to) {
  const ssa::Ref result = state.builder.new_tmp(to);
  state.builder.place({ssa::Operation{ssa::Op::Ext, type}, to, result, {value}});
  return result;
}

// Returns the Ref of the 0 or 1 produced by comparing a value with zero under a predicate, in the result class.
ssa::Ref compare_with_zero(FunctionState &state, ssa::Predicate predicate, ssa::Ref value, ssa::ValueClass from,
                           ssa::ValueClass to) {
  const ssa::Ref result = state.builder.new_tmp(to);
  const ssa::Operation compare{ssa::Op::Cmp, predicate, ssa::data_type_of(from)};
  state.builder.place({compare, to, result, {value, ssa::zero_con}});
  return result;
}

// Returns the Ref of a shift's right operand as the i16 taken by Shl, Sar and Shr. A constant keeps its Ref, since it
// has no class. A negative amount, or one at least the width of the promoted left operand, is undefined (C23 6.5.7p3),
// so the i16 truncation can change only undefined shifts.
std::expected<ssa::Ref, Unimplemented> lower_shift_amount(FunctionState &state, const Expression &amount_expression) {
  const auto cls = value_class_of(amount_expression.type.type, state.module.layout);
  if (!cls) return unimplemented(amount_expression);
  const auto amount = lower_expression(state, amount_expression);
  if (!amount || amount->kind == ssa::RefKind::Con || *cls == ssa::ValueClass::I16) return amount;
  return place_truncation(state, *amount, *cls, ssa::ValueClass::I16);
}

// Returns the Ref of applying a binary operator to integers. An arithmetic or bitwise operator converts both operands
// to the usual arithmetic type, which is also its result type (C23 6.5.5p4, 6.5.6p5, 6.5.10p3 to 6.5.12p3). A shift
// promotes each operand separately, and its result has the promoted type of the left operand (C23 6.5.7p3). A
// comparison converts its operands like an arithmetic operator and yields an int (C23 6.5.8p4, 6.5.8p7, 6.5.9p4,
// 6.5.9p5).
std::expected<ssa::Ref, Unimplemented> lower_binary(FunctionState &state, const Expression &expression,
                                                    const BinaryExpression &binary) {
  const auto row = std::ranges::find(binary_operations, binary.op, &BinaryOperation::op);
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  const auto operand_class = value_class_of(binary.lhs->type.type, state.module.layout);
  const auto traits = integer_traits(binary.lhs->type.type);
  if (row == binary_operations.end() || !cls || !operand_class || !traits || !is_integer(binary.rhs->type.type))
    return unimplemented(expression);
  const auto lhs = lower_expression(state, *binary.lhs);
  if (!lhs) return lhs;
  const bool is_shift = binary.op == expr::BinaryOp::ShiftLeft || binary.op == expr::BinaryOp::ShiftRight;
  const auto rhs = is_shift ? lower_shift_amount(state, *binary.rhs) : lower_expression(state, *binary.rhs);
  if (!rhs) return rhs;
  const ssa::Ref result = state.builder.new_tmp(*cls);
  const ssa::Op op = traits->is_signed ? row->signed_op : row->unsigned_op;
  const ssa::Predicate predicate = traits->is_signed ? row->signed_predicate : row->unsigned_predicate;
  const ssa::DataType data_type = op == ssa::Op::Cmp ? ssa::data_type_of(*operand_class) : ssa::DataType{};
  state.builder.place({ssa::Operation{op, predicate, data_type}, *cls, result, {*lhs, *rhs}});
  return result;
}

// Returns the Ref of '!' applied to an integer, as 0 == E with type int (C23 6.5.3.3p5). The operand keeps its class.
std::expected<ssa::Ref, Unimplemented> lower_logical_not(FunctionState &state, const Expression &expression,
                                                         const UnaryExpression &unary) {
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  const auto operand_class = value_class_of(unary.operand->type.type, state.module.layout);
  if (!cls || !operand_class || !is_integer(unary.operand->type.type)) return unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (!operand) return operand;
  return compare_with_zero(state, ssa::Predicate::Eq, *operand, *operand_class, *cls);
}

// Returns the Ref of a unary '+', '-' or '~' applied to an integer. The result has the promoted type of the
// operand (C23 6.5.3.3p2 to p4). Lower '~' as an exclusive or with -1, since the IL has no complement operation.
std::expected<ssa::Ref, Unimplemented> lower_unary(FunctionState &state, const Expression &expression,
                                                   const UnaryExpression &unary) {
  if (unary.op == expr::UnaryOp::LogicalNot) return lower_logical_not(state, expression, unary);
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  if (!cls || !is_integer(expression.type.type)) return unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (!operand || unary.op == expr::UnaryOp::Plus) return operand;
  const ssa::Ref result = state.builder.new_tmp(*cls);
  if (unary.op == expr::UnaryOp::Minus) state.builder.place({ssa::Op::Neg, *cls, result, {*operand}});
  else state.builder.place({ssa::Op::Xor, *cls, result, {*operand, state.builder.get_con({i64{-1}})}});
  return result;
}

// Returns true if the destination type represents every value of the source type, so a conversion leaves each one
// unchanged (C23 6.3.1.3p1).
bool represents_all_values(IntegerTraits from, IntegerTraits to) noexcept {
  if (from.is_signed == to.is_signed) return from.width <= to.width;
  else return !from.is_signed && from.width < to.width;
}

// Returns the Ref of a value converted to another class. Extends by the source signedness when the class widens,
// truncates when it narrows, and returns the value unchanged at equal size.
ssa::Ref change_class(FunctionState &state, ssa::Ref value, ssa::ValueClass from, ssa::ValueClass to,
                      bool is_signed) {
  if (ssa::size_of(to) > ssa::size_of(from))
    return place_extension(state, value, integer_data_type(is_signed, static_cast<u8>(8 * ssa::size_of(from))), to);
  else if (ssa::size_of(to) < ssa::size_of(from)) return place_truncation(state, value, from, to);
  else return value;
}

// The object designated by an lvalue (C23 6.3.2.1p1), as an address and an access.
struct LValue {
  ssa::Ref address;
  ObjectAccess access;
};

// Returns the address and access of the object designated by an lvalue, or Unimplemented for an lvalue that is not an
// identifier with a slot.
std::expected<LValue, Unimplemented> lower_lvalue(FunctionState &state, const Expression &lvalue) {
  const Expression &inner = ignore_parens(lvalue);
  const auto *reference = std::get_if<IdentifierReference>(&inner.node);
  const auto slot = reference ? state.slots.find(reference->entity) : state.slots.end();
  const auto access = object_access(inner.type.type, state.module.layout);
  if (slot == state.slots.end() || !access) return unimplemented(inner);
  return LValue{slot->second, *access};
}

// Returns the Ref of an integer operand converted to another integer type. A sub-word destination that cannot hold
// every source value is extended again from its width, which wraps the value modulo 2^N for an unsigned type (C23
// 6.3.1.3p2). For a signed type, C23 6.3.1.3p3 leaves the result implementation-defined, and GCC wraps it the same way.
// A conversion to bool compares with zero (C23 6.3.1.2p1). Converting an lvalue loads it first.
std::expected<ssa::Ref, Unimplemented> lower_conversion(FunctionState &state, const Expression &expression,
                                                        const Conversion &conversion) {
  const Expression &operand = *conversion.operand;
  const auto from = value_class_of(operand.type.type, state.module.layout);
  const auto to = object_access(expression.type.type, state.module.layout);
  const auto from_traits = integer_traits(operand.type.type);
  const auto to_traits = integer_traits(expression.type.type);
  if (!from || !to || !from_traits || !to_traits) return unimplemented(expression);
  const auto value = lower_operand(state, operand);
  if (!value) return value;
  else if (is_bool(expression.type.type)) return compare_with_zero(state, ssa::Predicate::Ne, *value, *from, to->cls);
  const ssa::Ref converted = change_class(state, *value, *from, to->cls, from_traits->is_signed);
  const auto sub_word = sub_word_type(*to);
  if (!sub_word || represents_all_values(*from_traits, *to_traits)) return converted;
  else return place_extension(state, converted, *sub_word, to->cls);
}

// Returns the Ref stored by a simple assignment, which is also the value of the assignment (C23 6.5.16p3). Returns
// Unimplemented for a compound assignment.
std::expected<ssa::Ref, Unimplemented> lower_assignment(FunctionState &state, const Expression &expression,
                                                        const AssignmentExpression &assignment) {
  if (assignment.op) return unimplemented(expression);
  const auto value = lower_expression(state, *assignment.value);
  if (!value) return value;
  const auto target = lower_lvalue(state, *assignment.target);
  if (!target) return std::unexpected(target.error());
  place_store(state, *value, target->address, target->access);
  return value;
}
} // namespace

std::expected<ssa::Ref, Unimplemented> lower_expression(FunctionState &state, const Expression &expression) {
  if (const auto *constant = std::get_if<IntegerConstant>(&expression.node))
    return lower_integer_constant(state, expression, *constant);
  else if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node))
    return lower_expression(state, *group->inner);
  else if (const auto *binary = std::get_if<BinaryExpression>(&expression.node))
    return lower_binary(state, expression, *binary);
  else if (const auto *unary = std::get_if<UnaryExpression>(&expression.node))
    return lower_unary(state, expression, *unary);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return lower_conversion(state, expression, *conversion);
  else if (const auto *assignment = std::get_if<AssignmentExpression>(&expression.node))
    return lower_assignment(state, expression, *assignment);
  else return unimplemented(expression);
}

std::expected<ssa::Ref, Unimplemented> lower_operand(FunctionState &state, const Expression &operand) {
  const Expression &inner = ignore_parens(operand);
  if (inner.category == ValueCategory::RValue) return lower_expression(state, inner);
  const auto lvalue = lower_lvalue(state, inner);
  if (!lvalue) return std::unexpected(lvalue.error());
  const ssa::Ref value = state.builder.new_tmp(lvalue->access.cls);
  const ssa::Operation load{ssa::Op::Load, lvalue->access.load};
  state.builder.place({load, lvalue->access.cls, value, {lvalue->address}});
  return value;
}

void place_store(FunctionState &state, ssa::Ref value, ssa::Ref address, const ObjectAccess &access) {
  const ssa::DataType type{ssa::Encoding::Bits, access.load.bits};
  // A Store has no result, so it carries I16, the only class its row allows.
  state.builder.place({ssa::Operation{ssa::Op::Store, type}, ssa::ValueClass::I16, {}, {value, address}});
}

} // namespace pepp::tc::c
