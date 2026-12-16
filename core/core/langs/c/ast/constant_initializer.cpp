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
#include "core/langs/c/ast/constant_initializer.hpp"
#include <variant>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the error as an unexpected value, replacing NotConstant (which reports a missing integer constant expression)
// with NotConstantInitializer. Other codes pass through.
std::unexpected<ConstantError> initializer_error(ConstantError error) {
  if (error.code == ConstantErrorCode::NotConstant) error.code = ConstantErrorCode::NotConstantInitializer;
  return std::unexpected(error);
}

std::expected<void, ConstantError> check_integer(const Expression &expression) {
  const auto value = evaluate_integer_constant(expression);
  if (value) return {};
  else return initializer_error(value.error());
}

// Returns the operand of an implicit conversion from a pointer or nullptr_t, or null for any other expression. Aside
// from pointer and nullptr_t initializers, only a _Bool initializer holds such a conversion (C23 6.5.16.1p1).
const Expression *converted_pointer_or_nullptr(const Expression &expression) noexcept {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  if (conversion && conversion->kind == ConversionKind::Implicit &&
      (is_pointer(conversion->operand->type.type) || is_nullptr_t(conversion->operand->type.type)))
    return conversion->operand;
  else return nullptr;
}

std::expected<void, ConstantError> check_arithmetic(const Expression &expression);

// Require the condition and the operand it selects to be constant. If evaluate_integer_constant fails on the condition,
// check both operands, since floating values cannot be computed yet.
std::expected<void, ConstantError> check_selected_arithmetic(const ConditionalExpression &conditional) {
  if (const auto checked = check_arithmetic(*conditional.condition); !checked) return checked;
  else if (const auto condition = evaluate_integer_constant(*conditional.condition))
    return check_arithmetic(evaluated_operand(conditional, *condition));
  else if (const auto when_true = check_arithmetic(*conditional.when_true); !when_true) return when_true;
  else return check_arithmetic(*conditional.when_false);
}

// Require constant operands in an expression the integer evaluator cannot compute.
std::expected<void, ConstantError> check_arithmetic_operands(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  if (std::holds_alternative<FloatConstant>(expression.node)) return {};
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return check_arithmetic(*conversion->operand);
  else if (const auto *unary = std::get_if<UnaryExpression>(&expression.node)) return check_arithmetic(*unary->operand);
  else if (const auto *binary = std::get_if<BinaryExpression>(&expression.node)) {
    if (const auto lhs = check_arithmetic(*binary->lhs); !lhs) return lhs;
    else return check_arithmetic(*binary->rhs);
  } else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return check_selected_arithmetic(*conditional);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

// Require an arithmetic constant expression (C23 6.6p10). Floating values (e.g., in '1.0 < 2.0') make the integer
// evaluator report NotConstant, so check the operands after that code.
std::expected<void, ConstantError> check_arithmetic(const Expression &expression) {
  if (!is_arithmetic(expression.type.type))
    return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
  else if (!integer_traits(expression.type.type)) return check_arithmetic_operands(expression);
  const auto value = evaluate_integer_constant(expression);
  if (value) return {};
  else if (value.error().code == ConstantErrorCode::NotConstant) return check_arithmetic_operands(expression);
  else return std::unexpected(value.error());
}

std::expected<void, ConstantError> check_address_constant(const Expression &expression);

// Every named object has static storage duration at file scope, so any identifier has a constant address (C23 6.6p11).
// A string literal also has a constant address, since its array has static storage duration (C23 6.4.5p6).
std::expected<void, ConstantError> check_designator(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  if (std::holds_alternative<IdentifierReference>(expression.node) ||
      std::holds_alternative<StringLiteral>(expression.node))
    return {};
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&expression.node))
    return check_address_constant(*indirection->operand);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

// Require an integer constant condition and an address constant in the operand it evaluates. Skip the other operand.
std::expected<void, ConstantError> check_selected_address(const ConditionalExpression &conditional) {
  const auto condition = evaluate_integer_constant(*conditional.condition);
  if (!condition) return initializer_error(condition.error());
  else return check_address_constant(evaluated_operand(conditional, *condition));
}

// Accept an address constant plus or minus an integer constant expression (C23 6.6p9). A binary expression of pointer
// type is always such a sum or difference.
std::expected<void, ConstantError> check_offset_address(const BinaryExpression &additive) {
  const bool is_pointer_first = is_pointer(additive.lhs->type.type);
  const Expression &pointer = is_pointer_first ? *additive.lhs : *additive.rhs;
  const Expression &offset = is_pointer_first ? *additive.rhs : *additive.lhs;
  if (const auto checked = check_address_constant(pointer); !checked) return checked;
  else return check_integer(offset);
}

// Reject an lvalue, since using it as a pointer reads an object (C23 6.6p12). Accept 'nullptr' (C23 6.6p11), '&', a
// decay, a converted integer constant expression or address constant, a pointer sum or difference, or a conditional
// with an address constant in the evaluated operand.
std::expected<void, ConstantError> check_address_constant(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  if (expression.category != ValueCategory::RValue)
    return constant_error(ConstantErrorCode::NotConstantInitializer, outer);
  else if (std::holds_alternative<NullptrConstant>(expression.node)) return {};
  else if (const auto *address = std::get_if<AddressOfExpression>(&expression.node))
    return check_designator(*address->operand);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node)) {
    if (conversion->kind == ConversionKind::Decay) return check_designator(*conversion->operand);
    else if (integer_traits(conversion->operand->type.type)) return check_integer(*conversion->operand);
    else return check_address_constant(*conversion->operand);
  } else if (const auto *additive = std::get_if<BinaryExpression>(&expression.node))
    return check_offset_address(*additive);
  else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return check_selected_address(*conditional);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

} // namespace

std::expected<void, ConstantError> check_constant_initializer(const Expression &initializer) {
  if (is_pointer(initializer.type.type) || is_nullptr_t(initializer.type.type))
    return check_address_constant(initializer);
  // A _Bool initialized from a pointer or nullptr_t requires an address constant, since initialization converts as
  // assignment does (C23 6.5.16.1p1, 6.6p9, 6.7.10p12).
  else if (const auto *operand = converted_pointer_or_nullptr(initializer)) return check_address_constant(*operand);
  else return check_arithmetic(initializer);
}

} // namespace pepp::tc::c
