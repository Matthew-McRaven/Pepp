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
#include "core/langs/c/parse/constant_expression.hpp"
#include <utility>
#include <variant>
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

std::expected<IntegerValue, ParseError> evaluate(const Expression &expression);

// Returns an error with the code, located at the expression.
std::unexpected<ParseError> failure(ParseErrorCode code, const Expression &expression) {
  return std::unexpected(ParseError{.code = code, .site = expression.site});
}

ParseErrorCode code_of(IntegerError error) noexcept {
  switch (error) {
  case IntegerError::DivisionByZero: return ParseErrorCode::ConstantDivisionByZero;
  case IntegerError::Overflow: return ParseErrorCode::ConstantOverflow;
  case IntegerError::ShiftOutOfRange: return ParseErrorCode::ConstantShiftOutOfRange;
  }
  std::unreachable();
}

// Returns true if the left operand of '&&' or '||' decides the result, so the right operand is not evaluated (C23
// 6.5.13p4, 6.5.14p4).
bool short_circuits(expr::BinaryOp op, IntegerValue lhs) noexcept {
  return (op == expr::BinaryOp::LogicalAnd && lhs.bits == 0) || (op == expr::BinaryOp::LogicalOr && lhs.bits != 0);
}

// Returns the floating constant the expression denotes, looking through parentheses and generic selections, or null if
// there is none.
const FloatConstant *floating_constant_of(const Expression &expression) noexcept {
  return std::get_if<FloatConstant>(&ignore_parens(expression).node);
}

// Returns the value, or an error located at the expression if the operation failed.
std::expected<IntegerValue, ParseError> attach_site(std::expected<IntegerValue, IntegerError> value,
                                                    const Expression &expression) {
  if (!value) return failure(code_of(value.error()), expression);
  else return *value;
}

// Evaluates each node kind that an integer constant expression allows. Every other kind is not constant.
struct Evaluate {
  const Expression &expression;

  std::expected<IntegerValue, ParseError> operator()(const IntegerConstant &constant) const {
    return IntegerValue{constant.value, expression.type.type};
  }

  std::expected<IntegerValue, ParseError> operator()(const SizeQueryExpression &query) const {
    return IntegerValue{query.value, expression.type.type};
  }

  std::expected<IntegerValue, ParseError> operator()(const ParenthesizedExpression &group) const {
    return evaluate(*group.inner);
  }

  std::expected<IntegerValue, ParseError> operator()(const GenericSelectionExpression &selection) const {
    return evaluate(*selection.result);
  }

  std::expected<IntegerValue, ParseError> operator()(const UnaryExpression &unary) const {
    const auto operand = evaluate(*unary.operand);
    if (!operand) return operand;
    else return attach_site(apply_unary(unary.op, *operand, expression.type.type), expression);
  }

  std::expected<IntegerValue, ParseError> operator()(const BinaryExpression &binary) const {
    const auto lhs = evaluate(*binary.lhs);
    if (!lhs) return lhs;
    else if (short_circuits(binary.op, *lhs))
      return IntegerValue{binary.op == expr::BinaryOp::LogicalOr, expression.type.type};
    const auto rhs = evaluate(*binary.rhs);
    if (!rhs) return rhs;
    else return attach_site(apply_binary(binary.op, *lhs, *rhs, expression.type.type), expression);
  }

  std::expected<IntegerValue, ParseError> operator()(const ConditionalExpression &conditional) const {
    const auto condition = evaluate(*conditional.condition);
    if (!condition) return condition;
    else return evaluate(evaluated_operand(conditional, *condition));
  }

  std::expected<IntegerValue, ParseError> operator()(const Conversion &conversion) const {
    if (conversion.kind == ConversionKind::Decay) return failure(ParseErrorCode::NotConstant, expression);
    else if (const auto *constant = cast_floating_constant(conversion))
      return attach_site(convert_floating(constant->value, expression.type.type), expression);
    const auto operand = evaluate(*conversion.operand);
    if (!operand) return operand;
    else return convert_integer(*operand, expression.type.type);
  }

  // An identifier, assignment, comma, address-of, indirection or call is not an integer constant (C23 6.6p3, p8).
  template <typename Node> std::expected<IntegerValue, ParseError> operator()(const Node &) const {
    return failure(ParseErrorCode::NotConstant, expression);
  }
};

std::expected<IntegerValue, ParseError> evaluate(const Expression &expression) {
  // Only an integer type of at most 64 bits has a value here.
  if (const auto traits = integer_traits(expression.type.type); !traits)
    return failure(ParseErrorCode::NotConstant, expression);
  else if (traits->width > 64) return failure(ParseErrorCode::ConstantTooWide, expression);
  else return std::visit(Evaluate{expression}, expression.node);
}

// Returns true if the expression is an integer constant expression with the value 0.
bool is_zero_constant(const Expression &expression) {
  const auto value = evaluate(expression);
  return value && value->bits == 0;
}

// Returns true if the type is a pointer to void with no qualifiers on void.
bool is_unqualified_void_pointer(const QualifiedType &type) noexcept {
  const auto *pointee = pointee_of(type.type);
  return pointee && is_void(pointee->type) && pointee->qualifiers == TypeQualifiers{};
}

} // namespace

const FloatConstant *cast_floating_constant(const Conversion &conversion) noexcept {
  return conversion.kind == ConversionKind::Explicit ? floating_constant_of(*conversion.operand) : nullptr;
}

const Expression &evaluated_operand(const ConditionalExpression &conditional, const IntegerValue &condition) noexcept {
  return condition.bits != 0 ? *conditional.when_true : *conditional.when_false;
}

std::expected<IntegerValue, ParseError> evaluate_integer_constant(const Expression &expression) {
  return evaluate(expression);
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
