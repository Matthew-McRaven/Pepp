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
#include <variant>
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/macros.hpp"
#include "core/type_traits.hpp"

namespace pepp::tc::c {

namespace {

// The initializer of a member omitted from a list. An empty list means zero (C23 6.7.10p20).
const Initializer zero_initializer{InitializerList{}};

using TypeTest = bool (*)(TypeRef) noexcept;

struct OperandRules {
  TypeTest allows;
  // Null for an integer constant expression, which allows no pointer difference.
  const DataLayout *layout = nullptr;
  // If true, reject even an operand that is not evaluated (e.g., 'x' in '1 ? 2 : x').
  bool check_unevaluated = false;
};

std::expected<ArithmeticValue, ConstantError> evaluate(const Expression &expression, const OperandRules &rules);

ConstantErrorCode code_of(IntegerError error) noexcept {
  switch (error) {
  case IntegerError::DivisionByZero: return ConstantErrorCode::DivisionByZero;
  case IntegerError::Overflow: return ConstantErrorCode::Overflow;
  case IntegerError::ShiftOutOfRange: return ConstantErrorCode::ShiftOutOfRange;
  }
  PEPP_UNREACHABLE();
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
  return std::holds_alternative<FloatingConstant>(operand->node) || named_constant_initializer(*operand).has_value();
}

// Returns the initializer of a member access on a named constant of structure or union type (C23 6.6p7).
std::expected<const Initializer *, ConstantError> member_initializer(const Expression &expression) {
  const auto &access = std::get<MemberAccessExpression>(expression.node);
  auto container = named_constant_initializer(*access.operand);
  // Follow a structure or union initialized by an expression to that expression's named constant.
  while (container && std::holds_alternative<Expression>(**container))
    container = named_constant_initializer(std::get<Expression>(**container));
  if (!container) return container;
  const auto &list = std::get<InitializerList>(**container);
  const auto &record = cast_as<RecordType>(access.operand->type.type);
  const auto index = member_index(record, *access.member);
  const auto at = std::ranges::find(list.elements, index, &InitializerElement::index);
  // A union constant's accessed member must be the initialized one (C23 6.6p16). An empty list initializes the first
  // named member (C23 6.7.10p11).
  if (at != list.elements.end()) return &at->value;
  else if (is_union(access.operand->type.type) &&
           !(list.elements.empty() && index == first_subobject(access.operand->type.type)))
    return constant_error(ConstantErrorCode::NotConstant, expression);
  else return &zero_initializer;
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
  const OperandRules &rules;

  std::expected<ArithmeticValue, ConstantError> operator()(const IntegerConstant &constant) const {
    return IntegerValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const EnumerationConstant &constant) const {
    return IntegerValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const FloatingConstant &constant) const {
    return FloatingValue{constant.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const SizeofAlignofExpression &sizeof_alignof) const {
    if (!sizeof_alignof.value) return constant_error(ConstantErrorCode::NotConstant, expression);
    else return IntegerValue{*sizeof_alignof.value, expression.type.type};
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const ParenthesizedExpression &group) const {
    return evaluate(*group.inner, rules);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const GenericSelectionExpression &selection) const {
    return evaluate(*selection.result, rules);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const UnaryExpression &unary) const {
    const auto operand = evaluate(*unary.operand, rules);
    if (!operand) return operand;
    else if (const auto *integer = std::get_if<IntegerValue>(&*operand))
      return attach_site(apply_unary(unary.op, *integer, expression.type.type), expression);
    else return apply_unary(unary.op, std::get<FloatingValue>(*operand), expression.type.type);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const BinaryExpression &binary) const {
    const TypeRef result = expression.type.type;
    if (rules.layout && binary.op == expr::BinaryOp::Subtract && is_pointer(binary.lhs->type.type))
      return evaluate_pointer_difference(expression, *rules.layout);
    const auto lhs = evaluate(*binary.lhs, rules);
    if (!lhs) return lhs;
    // Skip the right operand if the left one decides the result (C23 6.6p3, 6.5.13p4, 6.5.14p4).
    else if (expr::short_circuits(binary.op, is_nonzero(*lhs)))
      return check_unevaluated(*binary.rhs).transform([&] {
        return ArithmeticValue{IntegerValue{binary.op == expr::BinaryOp::LogicalOr, result}};
      });
    const auto rhs = evaluate(*binary.rhs, rules);
    if (!rhs) return rhs;
    // The operands of '&&' and '||' keep their own types, so test the right one against zero.
    else if (expr::is_logical_op(binary.op)) return IntegerValue{is_nonzero(*rhs), result};
    // The operands of every other operator are both integer or both floating.
    else if (const auto *left = std::get_if<IntegerValue>(&*lhs))
      return attach_site(apply_binary(binary.op, *left, std::get<IntegerValue>(*rhs), result), expression);
    else return apply_binary(binary.op, std::get<FloatingValue>(*lhs), std::get<FloatingValue>(*rhs), result);
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const ConditionalExpression &conditional) const {
    const auto condition = evaluate(*conditional.condition, rules);
    if (!condition) return condition;
    const Expression &unevaluated = is_nonzero(*condition) ? *conditional.when_false : *conditional.when_true;
    return check_unevaluated(unevaluated).and_then([&] {
      return evaluate(evaluated_operand(conditional, *condition), rules);
    });
  }

  std::expected<ArithmeticValue, ConstantError> operator()(const Conversion &conversion) const {
    if (conversion.kind == ConversionKind::Decay) return constant_error(ConstantErrorCode::NotConstant, expression);
    // C23 6.6p8 allows a floating or named constant of any arithmetic type as the immediate operand of a cast, even in
    // an integer constant expression.
    OperandRules operand_rules = rules;
    if (casts_immediate_constant(conversion)) operand_rules.allows = is_arithmetic;
    const auto operand = evaluate(*conversion.operand, operand_rules);
    if (!operand) return operand;
    else return attach_site(convert_arithmetic(*operand, expression.type.type), expression);
  }

  // Neither integer nor arithmetic constant expressions allow these nodes (C23 6.6p3, p8, p10).
  template <typename Node>
    requires is_one_of<Node, NullptrConstant, StringLiteral, EmbedExpression, AssignmentExpression, CommaExpression,
                       AddressOfExpression, IndirectionExpression, CallExpression, VaStartExpression, VaArgExpression,
                       VaEndExpression, VaCopyExpression, IncrementExpression>
  std::expected<ArithmeticValue, ConstantError> operator()(const Node &) const {
    return constant_error(ConstantErrorCode::NotConstant, expression);
  }

  // Evaluate a named constant (C23 6.6p6, p7, p8, p10).
  template <typename Node>
    requires is_one_of<Node, IdentifierReference, CompoundLiteral, MemberAccessExpression>
  std::expected<ArithmeticValue, ConstantError> operator()(const Node &) const {
    const auto initializer = named_constant_initializer(expression);
    if (!initializer) return std::unexpected(initializer.error());
    else if (const auto *value = std::get_if<Expression>(*initializer)) return evaluate(*value, rules);
    // An empty list holds zero (C23 6.7.10p11). Only arithmetic types reach this overload, because the caller's type
    // test excludes the others.
    else if (const TypeRef type = expression.type.type; is_integer(type)) return IntegerValue{0, type};
    else return FloatingValue{0.0, type};
  }

  // Returns only a NotConstant error, since an operand that is not evaluated may divide by zero.
  std::expected<void, ConstantError> check_unevaluated(const Expression &operand) const {
    if (!rules.check_unevaluated) return {};
    const auto value = evaluate(operand, rules);
    if (!value && value.error().code == ConstantErrorCode::NotConstant) return std::unexpected(value.error());
    else return {};
  }
};

std::expected<ArithmeticValue, ConstantError> evaluate(const Expression &expression, const OperandRules &rules) {
  if (!rules.allows(expression.type.type)) return constant_error(ConstantErrorCode::NotConstant, expression);
  else return std::visit(Evaluate{expression, rules}, expression.node);
}

std::expected<IntegerValue, ConstantError> evaluate_integer(const Expression &expression, bool check_unevaluated) {
  const auto value = evaluate(expression, {.allows = is_integer, .check_unevaluated = check_unevaluated});
  if (!value) return std::unexpected(value.error());
  // The is_integer test rules out a FloatingValue, so std::get cannot throw.
  else return std::get<IntegerValue>(*value);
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
  return evaluate_integer(expression, true);
}

std::expected<IntegerValue, ConstantError> fold_integer_constant(const Expression &expression) {
  return evaluate_integer(expression, false);
}

std::expected<ArithmeticValue, ConstantError> evaluate_arithmetic_constant(const Expression &expression,
                                                                           const DataLayout &layout) {
  return evaluate(expression, {.allows = is_arithmetic, .layout = &layout});
}

std::expected<const Initializer *, ConstantError> named_constant_initializer(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  const Initializer *constant = nullptr;
  if (const auto *reference = std::get_if<IdentifierReference>(&expression.node)) constant = reference->named_constant;
  else if (const auto *literal = std::get_if<CompoundLiteral>(&expression.node)) constant = literal->named_constant;
  else if (std::holds_alternative<MemberAccessExpression>(expression.node)) return member_initializer(expression);
  // Reading a structure or union lvalue applies an implicit conversion, so look through it.
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node);
           conversion && conversion->kind == ConversionKind::Implicit && is_record(expression.type.type))
    return named_constant_initializer(*conversion->operand);
  if (constant) return constant;
  else return constant_error(ConstantErrorCode::NotConstant, expression);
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
