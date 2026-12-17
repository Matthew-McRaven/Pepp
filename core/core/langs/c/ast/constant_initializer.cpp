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
#include <cmath>
#include <variant>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the error as an unexpected value. Report NotConstant as NotConstantInitializer, since the NotConstant
// diagnostic asks for an integer constant expression.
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

// Require a named constant (C23 6.6p7, p9), since it is the only constant expression of structure or union type.
std::expected<void, ConstantError> check_record_constant(const Expression &expression) {
  const auto constant = named_constant_initializer(expression);
  if (constant) return {};
  else return initializer_error(constant.error());
}

// Require an arithmetic constant expression (C23 6.6p10).
std::expected<void, ConstantError> check_arithmetic(const Expression &expression) {
  const auto value = evaluate_arithmetic_constant(expression);
  if (value) return {};
  else return initializer_error(value.error());
}

std::expected<void, ConstantError> check_address_constant(const Expression &expression);

// A pointer to a function, or to an object with static storage duration, is an address constant (C23 6.6p11). A string
// literal's array (C23 6.4.5p6) and a compound literal outside a function body (C23 6.5.2.5p4, p5) have static storage
// duration. Member access may form the pointer (C23 6.6p12).
std::expected<void, ConstantError> check_designator(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  const auto *reference = std::get_if<IdentifierReference>(&expression.node);
  const auto *literal = std::get_if<CompoundLiteral>(&expression.node);
  if ((reference && reference->duration == StorageDuration::Static) ||
      (literal && literal->duration == StorageDuration::Static) ||
      std::holds_alternative<StringLiteral>(expression.node))
    return {};
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&expression.node))
    return check_address_constant(*indirection->operand);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&expression.node))
    return check_designator(*access->operand);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

// The condition must be an arithmetic constant and the selected operand an address constant. Skip the other operand.
std::expected<void, ConstantError> check_selected_address(const ConditionalExpression &conditional) {
  const auto condition = evaluate_arithmetic_constant(*conditional.condition);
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

// Accept a named constant (C23 6.6p9), 'nullptr' (C23 6.6p11), '&', a decay, a converted integer constant expression or
// address constant, a pointer sum or difference, or a conditional with an address constant in the evaluated operand.
// Reject any other lvalue, since using it as a pointer reads an object (C23 6.6p12).
std::expected<void, ConstantError> check_address_constant(const Expression &outer) {
  const auto &expression = ignore_parens(outer);
  if (named_constant_initializer(expression)) return {};
  else if (expression.category != ValueCategory::RValue)
    return constant_error(ConstantErrorCode::NotConstantInitializer, outer);
  else if (std::holds_alternative<NullptrConstant>(expression.node)) return {};
  else if (const auto *address = std::get_if<AddressOfExpression>(&expression.node))
    return check_designator(*address->operand);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node)) {
    if (conversion->kind == ConversionKind::Decay) return check_designator(*conversion->operand);
    else if (is_integer(conversion->operand->type.type)) return check_integer(*conversion->operand);
    else return check_address_constant(*conversion->operand);
  } else if (const auto *additive = std::get_if<BinaryExpression>(&expression.node))
    return check_offset_address(*additive);
  else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return check_selected_address(*conditional);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

// Returns an rvalue of the given type, holding the value as an IntegerConstant or FloatConstant.
Expression constant_of(const ArithmeticValue &value, TypeRef type, SourceSite site) {
  if (const auto *integer = std::get_if<IntegerValue>(&value))
    return {{type, {}}, ValueCategory::RValue, site, IntegerConstant{integer->bits}};
  else return {{type, {}}, ValueCategory::RValue, site, FloatConstant{std::get<FloatValue>(value).value}};
}

// Returns true if converting an arithmetic value to another type preserves the value (C23 6.7.1p5).
bool keeps_value(const ArithmeticValue &value, const ArithmeticValue &converted) {
  const auto *integer = std::get_if<IntegerValue>(&value);
  const auto *floating = std::get_if<FloatValue>(&value);
  // A round trip restores the sign lost in an unsigned type, so test the range of an integer.
  if (const auto *target = std::get_if<IntegerValue>(&converted); integer && target)
    return fits(*integer, target->type);
  // A NaN is unequal to itself, so the comparison below fails. Every floating type represents a NaN.
  else if (floating && std::isnan(floating->value)) return std::holds_alternative<FloatValue>(converted);
  const auto restored = convert_arithmetic(converted, integer ? integer->type : floating->type);
  return restored && *restored == value;
}

} // namespace

std::expected<Initializer, ConstantError> evaluate_named_constant(const Expression &initializer, TypeRef type) {
  if (is_pointer(type)) {
    if (is_null_pointer_constant(initializer)) return initializer;
    else return constant_error(ConstantErrorCode::NotNullPointerConstant, initializer);
  } else if (is_nullptr_t(type) || is_record(type)) {
    if (const auto checked = check_constant_initializer(initializer); !checked) return std::unexpected(checked.error());
    else return initializer;
  }
  const auto value = evaluate_arithmetic_constant(initializer);
  if (!value) return initializer_error(value.error());
  const auto converted = convert_arithmetic(*value, type);
  if (!converted || !keeps_value(*value, *converted))
    return constant_error(ConstantErrorCode::NotRepresentable, initializer);
  // An integer object needs an integer constant expression (C23 6.7.1p5).
  else if (is_integer(type)) {
    if (const auto integer = evaluate_integer_constant(initializer); !integer) return std::unexpected(integer.error());
  }
  return constant_of(*converted, type, initializer.site);
}

std::expected<Initializer, ConstantError> evaluate_named_constant_initializer(const Expression &converted,
                                                                              TypeRef type) {
  // evaluate_named_constant tests the value before conversion, so look through the implicit conversion that
  // convert_for_assignment adds.
  const auto *conversion = std::get_if<Conversion>(&converted.node);
  const auto &initializer =
      conversion && conversion->kind == ConversionKind::Implicit ? *conversion->operand : converted;
  return evaluate_named_constant(initializer, type);
}

std::expected<void, ConstantError> check_constant_initializer(const Expression &initializer) {
  if (is_pointer(initializer.type.type) || is_nullptr_t(initializer.type.type))
    return check_address_constant(initializer);
  // A _Bool initialized from a pointer or nullptr_t requires an address constant, since initialization converts as
  // assignment does (C23 6.5.16.1p1, 6.6p9, 6.7.10p12).
  else if (const auto *operand = converted_pointer_or_nullptr(initializer)) return check_address_constant(*operand);
  else if (is_record(initializer.type.type)) return check_record_constant(initializer);
  else return check_arithmetic(initializer);
}

} // namespace pepp::tc::c
