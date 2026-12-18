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

// The signed and unsigned IL operations for a C binary operator, selected by the signedness of the left operand.
struct BinaryOperation {
  expr::BinaryOp op;
  ssa::Op signed_op;
  ssa::Op unsigned_op;
};

// The operators of C23 6.5.5 to 6.5.7 and 6.5.10 to 6.5.12. Signed '>>' of a negative value is implementation-defined
// (C23 6.5.7p5), so we select Sar, which keeps the sign.
constexpr std::array binary_operations{
    BinaryOperation{expr::BinaryOp::Multiply, ssa::Op::Mul, ssa::Op::Mul},
    BinaryOperation{expr::BinaryOp::Divide, ssa::Op::Div, ssa::Op::Udiv},
    BinaryOperation{expr::BinaryOp::Modulo, ssa::Op::Rem, ssa::Op::Urem},
    BinaryOperation{expr::BinaryOp::Add, ssa::Op::Add, ssa::Op::Add},
    BinaryOperation{expr::BinaryOp::Subtract, ssa::Op::Sub, ssa::Op::Sub},
    BinaryOperation{expr::BinaryOp::ShiftLeft, ssa::Op::Shl, ssa::Op::Shl},
    BinaryOperation{expr::BinaryOp::ShiftRight, ssa::Op::Sar, ssa::Op::Shr},
    BinaryOperation{expr::BinaryOp::BitAnd, ssa::Op::And, ssa::Op::And},
    BinaryOperation{expr::BinaryOp::BitXor, ssa::Op::Xor, ssa::Op::Xor},
    BinaryOperation{expr::BinaryOp::BitOr, ssa::Op::Or, ssa::Op::Or},
};

// Returns the Ref of a shift's right operand as the i16 taken by Shl, Sar and Shr. A constant keeps its Ref, since it
// has no class. A negative amount, or one at least the width of the promoted left operand, is undefined (C23 6.5.7p3),
// so the i16 truncation can change only undefined shifts.
std::expected<ssa::Ref, Unimplemented> lower_shift_amount(FunctionState &state, const Expression &amount_expression) {
  const auto cls = value_class_of(amount_expression.type.type, state.module.layout);
  if (!cls) return unimplemented(amount_expression);
  const auto amount = lower_expression(state, amount_expression);
  if (!amount || amount->kind == ssa::RefKind::Con || *cls == ssa::ValueClass::I16) return amount;
  const ssa::Ref narrowed = state.builder.new_tmp(ssa::ValueClass::I16);
  const ssa::Operation truncate{ssa::Op::Trunc, ssa::data_type_of(*cls)};
  state.builder.place({truncate, ssa::ValueClass::I16, narrowed, {*amount}});
  return narrowed;
}

// Returns the Ref of applying an arithmetic, bitwise or shift operator to integers. Both operands and the result have
// their usual arithmetic type (C23 6.5.5p4, 6.5.6p5, 6.5.10p3 to 6.5.12p3). For a shift, the result has the promoted
// type of the left operand (C23 6.5.7p3).
std::expected<ssa::Ref, Unimplemented> lower_binary(FunctionState &state, const Expression &expression,
                                                    const BinaryExpression &binary) {
  const auto row = std::ranges::find(binary_operations, binary.op, &BinaryOperation::op);
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  const auto traits = integer_traits(binary.lhs->type.type);
  if (row == binary_operations.end() || !cls || !traits || !is_integer(binary.rhs->type.type))
    return unimplemented(expression);
  const auto lhs = lower_expression(state, *binary.lhs);
  if (!lhs) return lhs;
  const bool is_shift = binary.op == expr::BinaryOp::ShiftLeft || binary.op == expr::BinaryOp::ShiftRight;
  const auto rhs = is_shift ? lower_shift_amount(state, *binary.rhs) : lower_expression(state, *binary.rhs);
  if (!rhs) return rhs;
  const ssa::Ref result = state.builder.new_tmp(*cls);
  state.builder.place({traits->is_signed ? row->signed_op : row->unsigned_op, *cls, result, {*lhs, *rhs}});
  return result;
}

// Returns the Ref of a unary '+', '-' or '~' applied to an integer. The result has the promoted type of the
// operand (C23 6.5.3.3p2 to p4). Lower '~' as an exclusive or with -1, since the IL has no complement operation.
std::expected<ssa::Ref, Unimplemented> lower_unary(FunctionState &state, const Expression &expression,
                                                   const UnaryExpression &unary) {
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  if (!cls || !is_integer(expression.type.type) || unary.op == expr::UnaryOp::LogicalNot)
    return unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (!operand || unary.op == expr::UnaryOp::Plus) return operand;
  const ssa::Ref result = state.builder.new_tmp(*cls);
  if (unary.op == expr::UnaryOp::Minus) state.builder.place({ssa::Op::Neg, *cls, result, {*operand}});
  else state.builder.place({ssa::Op::Xor, *cls, result, {*operand, state.builder.get_con({i64{-1}})}});
  return result;
}

// Returns the operand's Ref, since a conversion between rvalues of one class changes no bits.
std::expected<ssa::Ref, Unimplemented> lower_conversion(FunctionState &state, const Expression &expression,
                                                        const Conversion &conversion) {
  const Expression &operand = *conversion.operand;
  const auto from = value_class_of(operand.type.type, state.module.layout);
  const auto to = value_class_of(expression.type.type, state.module.layout);
  if (operand.category != ValueCategory::RValue || !from || from != to) return unimplemented(expression);
  return lower_expression(state, operand);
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
  else return unimplemented(expression);
}

} // namespace pepp::tc::c
