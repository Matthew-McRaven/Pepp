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
#include "core/langs/c/parse/constant_initializer.hpp"
#include <variant>
#include "core/langs/c/parse/constant_expression.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

std::unexpected<ParseError> not_constant(const Expression &expression) {
  return std::unexpected(ParseError{.code = ParseErrorCode::NotConstantInitializer, .site = expression.site});
}

// Returns the error as an unexpected value, replacing NotConstant (which reports a missing integer constant expression)
// with NotConstantInitializer. Other codes pass through.
std::unexpected<ParseError> initializer_error(ParseError error) {
  if (error.code == ParseErrorCode::NotConstant) error.code = ParseErrorCode::NotConstantInitializer;
  return std::unexpected(error);
}

std::expected<void, ParseError> check_integer(const Expression &expression) {
  const auto value = evaluate_integer_constant(expression);
  if (value) return {};
  else return initializer_error(value.error());
}

// Returns true if the expression converts a floating operand, which the integer evaluator cannot read, unless the
// expression is an explicit cast of a floating constant.
bool converts_floating(const Expression &expression) noexcept {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  return conversion && is_arithmetic(conversion->operand->type.type) &&
         !integer_traits(conversion->operand->type.type) && !cast_floating_constant(*conversion);
}

// Returns the operand of an implicit conversion from a pointer, or null for any other expression. Only a _Bool
// initializer holds such a conversion (C23 6.5.16.1p1).
const Expression *converted_pointer(const Expression &expression) noexcept {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  if (conversion && conversion->kind == ConversionKind::Implicit && is_pointer(conversion->operand->type.type))
    return conversion->operand;
  else return nullptr;
}

// Require every operand to be constant, since floating values have no evaluator yet.
std::expected<void, ParseError> check_arithmetic(const Expression &expression) {
  if (std::holds_alternative<FloatConstant>(expression.node)) return {};
  else if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node))
    return check_constant_initializer(*group->inner);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return check_constant_initializer(*conversion->operand);
  else if (const auto *unary = std::get_if<UnaryExpression>(&expression.node))
    return check_constant_initializer(*unary->operand);
  else if (const auto *binary = std::get_if<BinaryExpression>(&expression.node)) {
    if (const auto lhs = check_constant_initializer(*binary->lhs); !lhs) return lhs;
    else return check_constant_initializer(*binary->rhs);
  } else return not_constant(expression);
}

std::expected<void, ParseError> check_address_constant(const Expression &expression);

// Every named object has static storage duration at file scope, so any identifier has a constant address (C23 6.6p11).
// A string literal also has a constant address, since its array has static storage duration (C23 6.4.5p6).
std::expected<void, ParseError> check_designator(const Expression &expression) {
  if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node))
    return check_designator(*group->inner);
  else if (std::holds_alternative<IdentifierReference>(expression.node) ||
           std::holds_alternative<StringLiteral>(expression.node))
    return {};
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&expression.node))
    return check_address_constant(*indirection->operand);
  else return not_constant(expression);
}

// Require an integer constant condition and an address constant in the operand it evaluates. Skip the other operand.
std::expected<void, ParseError> check_selected_address(const ConditionalExpression &conditional) {
  const auto condition = evaluate_integer_constant(*conditional.condition);
  if (!condition) return initializer_error(condition.error());
  else return check_address_constant(evaluated_operand(conditional, *condition));
}

// Accept an address constant plus or minus an integer constant expression (C23 6.6p9). A binary expression of pointer
// type is always such a sum or difference.
std::expected<void, ParseError> check_offset_address(const BinaryExpression &additive) {
  const bool is_pointer_first = is_pointer(additive.lhs->type.type);
  const Expression &pointer = is_pointer_first ? *additive.lhs : *additive.rhs;
  const Expression &offset = is_pointer_first ? *additive.rhs : *additive.lhs;
  if (const auto checked = check_address_constant(pointer); !checked) return checked;
  else return check_integer(offset);
}

// Reject an lvalue, since using it as a pointer reads an object (C23 6.6p12). Accept '&', a decay, a conversion of
// another address constant, a pointer sum or difference, or a conditional whose evaluated operand is an address
// constant.
std::expected<void, ParseError> check_address_constant(const Expression &expression) {
  if (expression.category != ValueCategory::RValue) return not_constant(expression);
  else if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node))
    return check_address_constant(*group->inner);
  else if (const auto *address = std::get_if<AddressOfExpression>(&expression.node))
    return check_designator(*address->operand);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return conversion->kind == ConversionKind::Decay ? check_designator(*conversion->operand)
                                                     : check_constant_initializer(*conversion->operand);
  else if (const auto *additive = std::get_if<BinaryExpression>(&expression.node))
    return check_offset_address(*additive);
  else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return check_selected_address(*conditional);
  else return not_constant(expression);
}

} // namespace

std::expected<void, ParseError> check_constant_initializer(const Expression &initializer) {
  if (is_pointer(initializer.type.type)) return check_address_constant(initializer);
  else if (const auto *pointer = converted_pointer(initializer)) return check_address_constant(*pointer);
  else if (integer_traits(initializer.type.type) && !converts_floating(initializer)) return check_integer(initializer);
  else if (is_arithmetic(initializer.type.type)) return check_arithmetic(initializer);
  else return not_constant(initializer);
}

} // namespace pepp::tc::c
