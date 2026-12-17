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
#include "core/langs/c/ast/constant_expression.hpp"
#include <algorithm>
#include <optional>
#include <utility>
#include <variant>
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// A predicate selecting the operand types allowed in one kind of constant expression.
using TypeTest = bool (*)(TypeRef) noexcept;

std::expected<ArithmeticValue, ConstantError> evaluate(const Expression &expression, TypeTest allows);

ConstantErrorCode code_of(IntegerError error) noexcept {
  switch (error) {
  case IntegerError::DivisionByZero: return ConstantErrorCode::DivisionByZero;
  case IntegerError::Overflow: return ConstantErrorCode::Overflow;
  case IntegerError::ShiftOutOfRange: return ConstantErrorCode::ShiftOutOfRange;
  }
  std::unreachable();
}

// Returns true for an explicit cast of a floating or named constant (C23 6.6p8). Looks through parentheses and generic
// selections (C23 6.5.1p5, 6.5.1.1p4).
bool casts_immediate_constant(const Conversion &conversion) noexcept {
  if (conversion.kind != ConversionKind::Explicit) return false;
  const Expression *operand = &ignore_parens(*conversion.operand);
  // The parser wraps a cast's lvalue operand in an implicit conversion.
  if (const auto *implicit = std::get_if<Conversion>(&operand->node);
      implicit && implicit->kind == ConversionKind::Implicit)
    operand = &ignore_parens(*implicit->operand);
  return std::holds_alternative<FloatConstant>(operand->node) || is_named_constant(*operand);
}

// Returns the named constant of an identifier reference or compound literal, or null for any other expression (C23
// 6.6p6, p7).
const NamedConstant *named_constant_of(const Expression &expression) noexcept {
  if (const auto *reference = std::get_if<IdentifierReference>(&expression.node)) return reference->named_constant;
  else if (const auto *literal = std::get_if<CompoundLiteral>(&expression.node)) return literal->named_constant;
  else return nullptr;
}

// Returns the initializer of the subobject reached by member accesses of a named constant, or none if that subobject
// holds zero (C23 6.6p7, 6.7.10p11).
std::expected<std::optional<Initializer>, ConstantError> member_initializer(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  if (const auto *constant = named_constant_of(expression); constant && constant->initializer)
    return Initializer{*constant->initializer};
  const auto *access = std::get_if<MemberAccessExpression>(&expression.node);
  if (!access) return constant_error(ConstantErrorCode::NotConstant, expression);
  const auto container = member_initializer(*access->operand);
  if (!container) return container;
  // Treat an aggregate or union without an initializer as an empty list (C23 6.7.10p11).
  static const InitializerList empty;
  const auto *list = *container ? std::get_if<InitializerList>(&**container) : &empty;
  if (!list) return constant_error(ConstantErrorCode::NotConstant, expression);
  const auto &record = *std::get<const RecordType *>(access->operand->type.type);
  const auto index = member_index(record, *access->member);
  const auto at = std::ranges::find(list->elements, index, &InitializerElement::index);
  // A union constant's accessed member must be the initialized one (C23 6.6p16). An empty list initializes the first
  // named member (C23 6.7.10p11).
  if (at != list->elements.end()) return at->value;
  else if (is_union(access->operand->type.type) &&
           !(list->elements.empty() && index == first_subobject(access->operand->type.type)))
    return constant_error(ConstantErrorCode::NotConstant, expression);
  else return std::nullopt;
}

// Returns the value, or an error located at the expression if the operation failed.
std::expected<ArithmeticValue, ConstantError> attach_site(std::expected<ArithmeticValue, IntegerError> value,
                                                          const Expression &expression) {
  if (!value) return constant_error(code_of(value.error()), expression);
  else return *value;
}

// Evaluates one node of a constant expression. Reject an operation with a result unrepresentable in its type (C23
// 6.5p5, 6.6p4). Integer and arithmetic constant expressions differ in their allowed operand types (C23 6.6p8, p10).
struct Evaluate {
  const Expression &expression;
  TypeTest allows;

  std::expected<ArithmeticValue, ConstantError> operator()(const IntegerConstant &constant) const {
    return IntegerValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const EnumerationConstant &constant) const {
    return IntegerValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const FloatConstant &constant) const {
    return FloatValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const SizeQueryExpression &query) const {
    return IntegerValue{query.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const ParenthesizedExpression &group) const {
    return evaluate(*group.inner, allows);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const GenericSelectionExpression &selection) const {
    return evaluate(*selection.result, allows);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const UnaryExpression &unary) const {
    const auto operand = evaluate(*unary.operand, allows);
    if (!operand) return operand;
    else if (const auto *integer = std::get_if<IntegerValue>(&*operand))
      return attach_site(apply_unary(unary.op, *integer, expression.type.type), expression);
    else return apply_unary(unary.op, std::get<FloatValue>(*operand), expression.type.type);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const BinaryExpression &binary) const {
    const TypeRef result = expression.type.type;
    const auto lhs = evaluate(*binary.lhs, allows);
    if (!lhs) return lhs;
    // Skip the right operand if the left one decides the result (C23 6.6p3, 6.5.13p4, 6.5.14p4).
    else if (expr::short_circuits(binary.op, is_nonzero(*lhs)))
      return IntegerValue{binary.op == expr::BinaryOp::LogicalOr, result};
    const auto rhs = evaluate(*binary.rhs, allows);
    if (!rhs) return rhs;
    // The operands of '&&' and '||' keep their own types, so test the right one against zero.
    else if (expr::is_logical_op(binary.op)) return IntegerValue{is_nonzero(*rhs), result};
    // The operands of every other operator are both integer or both floating.
    else if (const auto *left = std::get_if<IntegerValue>(&*lhs))
      return attach_site(apply_binary(binary.op, *left, std::get<IntegerValue>(*rhs), result), expression);
    else return apply_binary(binary.op, std::get<FloatValue>(*lhs), std::get<FloatValue>(*rhs), result);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const ConditionalExpression &conditional) const {
    const auto condition = evaluate(*conditional.condition, allows);
    if (!condition) return condition;
    else return evaluate(evaluated_operand(conditional, *condition), allows);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const Conversion &conversion) const {
    if (conversion.kind == ConversionKind::Decay) return constant_error(ConstantErrorCode::NotConstant, expression);
    // C23 6.6p8 allows a floating or named constant of any arithmetic type as the immediate operand of a cast, even in
    // an integer constant expression.
    const TypeTest operand_test = casts_immediate_constant(conversion) ? is_arithmetic : allows;
    const auto operand = evaluate(*conversion.operand, operand_test);
    if (!operand) return operand;
    else return attach_site(convert_arithmetic(*operand, expression.type.type), expression);
  }

  // Returns the value of a named constant of arithmetic type (C23 6.6p6, p7, p8, p10), or an error if it has none.
  std::expected<ArithmeticValue, ConstantError> constant_value_of(const NamedConstant *constant) const {
    if (constant && constant->value) return *constant->value;
    else return constant_error(ConstantErrorCode::NotConstant, expression);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const IdentifierReference &reference) const {
    return constant_value_of(reference.named_constant);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const CompoundLiteral &literal) const {
    return constant_value_of(literal.named_constant);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const MemberAccessExpression &) const {
    const auto initializer = member_initializer(expression);
    if (!initializer) return std::unexpected(initializer.error());
    // A member with no initializer holds zero (C23 6.7.10p11). The caller's type test already limited it to arithmetic.
    else if (!*initializer) {
      const TypeRef type = expression.type.type;
      if (is_integer(type)) return IntegerValue{0, type};
      else return FloatValue{0.0, type};
    } else if (const auto *value = std::get_if<Expression>(&**initializer)) return evaluate(*value, allows);
    else return constant_error(ConstantErrorCode::NotConstant, expression);
  }

  // Neither integer nor arithmetic constant expressions allow any other node (C23 6.6p3, p8, p10).
  template <typename Node> std::expected<ArithmeticValue, ConstantError> operator()(const Node &) const {
    return constant_error(ConstantErrorCode::NotConstant, expression);
  }
};

std::expected<ArithmeticValue, ConstantError> evaluate(const Expression &expression, TypeTest allows) {
  if (!allows(expression.type.type)) return constant_error(ConstantErrorCode::NotConstant, expression);
  else return std::visit(Evaluate{expression, allows}, expression.node);
}

// Returns true if the expression is an integer constant expression with the value 0.
bool is_zero_constant(const Expression &expression) {
  const auto value = evaluate_integer_constant(expression);
  return value && value->bits == 0;
}

// Returns true if the type is a pointer to void with no qualifiers on void.
bool is_unqualified_void_pointer(const QualifiedType &type) noexcept {
  const auto *pointee = pointee_of(type.type);
  return pointee && is_void(pointee->type) && pointee->qualifiers == TypeQualifiers{};
}

} // namespace

std::unexpected<ConstantError> constant_error(ConstantErrorCode code, const Expression &expression) {
  return std::unexpected(ConstantError{.code = code, .site = expression.site});
}

const Expression &evaluated_operand(const ConditionalExpression &conditional,
                                    const ArithmeticValue &condition) noexcept {
  return is_nonzero(condition) ? *conditional.when_true : *conditional.when_false;
}

std::expected<IntegerValue, ConstantError> evaluate_integer_constant(const Expression &expression) {
  const auto value = evaluate(expression, is_integer);
  if (!value) return std::unexpected(value.error());
  // The is_integer test rules out a FloatValue, so std::get cannot throw.
  else return std::get<IntegerValue>(*value);
}

std::expected<ArithmeticValue, ConstantError> evaluate_arithmetic_constant(const Expression &expression) {
  return evaluate(expression, is_arithmetic);
}

bool is_named_constant(const Expression &expression) {
  const auto &inner = ignore_parens(expression);
  if (named_constant_of(inner)) return true;
  else if (const auto *access = std::get_if<MemberAccessExpression>(&inner.node))
    return is_named_constant(*access->operand);
  else return false;
}

bool is_null_pointer_constant(const Expression &expression) {
  const auto &inner = ignore_parens(expression);
  if (std::holds_alternative<NullptrConstant>(inner.node)) return true;
  else if (const auto *cast = std::get_if<Conversion>(&inner.node);
           cast && cast->kind == ConversionKind::Explicit && is_unqualified_void_pointer(inner.type))
    return is_zero_constant(*cast->operand);
  else return is_zero_constant(inner);
}

} // namespace pepp::tc::c
