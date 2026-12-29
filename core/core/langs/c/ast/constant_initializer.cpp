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
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// Returns the error as an unexpected value. Report NotConstant as NotConstantInitializer, since the NotConstant
// diagnostic asks for an integer constant expression.
std::unexpected<ConstantError> initializer_error(ConstantError error) {
  if (error.code == ConstantErrorCode::NotConstant) error.code = ConstantErrorCode::NotConstantInitializer;
  return std::unexpected(error);
}

// Returns the value of an integer constant expression, reporting NotConstant as NotConstantInitializer.
std::expected<IntegerValue, ConstantError> evaluate_integer(const Expression &expression) {
  const auto value = evaluate_integer_constant(expression);
  if (value) return value;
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

// Require a named constant or a compound literal constant, the only constant expressions of structure or union type
// (C23 6.6p6, p7, p9).
std::expected<void, ConstantError> check_record_constant(const Expression &expression) {
  const auto constant = named_constant_initializer(expression);
  if (constant) return {};
  else return initializer_error(constant.error());
}

// Require an arithmetic constant expression (C23 6.6p10).
std::expected<void, ConstantError> check_arithmetic(const Expression &expression, const DataLayout &layout) {
  const auto value = evaluate_arithmetic_constant(expression, layout);
  if (value) return {};
  else return initializer_error(value.error());
}

// Returns the value reduced to the width of a pointer.
u64 wrap_to_pointer(u64 value, const DataLayout &layout) { return value & bits::mask(layout.ptr_t.size); }

// Returns the address moved by a number of bytes, modulo the width of a pointer.
AddressConstant add_bytes(AddressConstant address, u64 bytes, const DataLayout &layout) {
  address.offset = wrap_to_pointer(address.offset + bytes, layout);
  return address;
}

// Returns the address constant for an integer constant expression converted to a pointer. C23 6.3.2.3p5 leaves the
// result implementation-defined, so extend a signed value by its sign to the width of a pointer.
AddressConstant integer_address(IntegerValue value, const DataLayout &layout) {
  return {.offset = wrap_to_pointer(static_cast<u64>(as_signed(value)), layout)};
}

// A pointer to a function, or to an object with static storage duration, is an address constant (C23 6.6p11). A string
// literal's array (C23 6.4.5p6) and a compound literal outside a function body (C23 6.5.2.5p4, p5) have static storage
// duration. Member access may form the pointer (C23 6.6p12). Add the offset of the member to the address of its
// operand.
std::expected<AddressConstant, ConstantError> evaluate_designator(const Expression &outer, const DataLayout &layout) {
  const auto &expression = ignore_parens(outer);
  const auto *reference = std::get_if<IdentifierReference>(&expression.node);
  const auto *literal = std::get_if<CompoundLiteral>(&expression.node);
  if (reference && reference->duration == StorageDuration::Static) return AddressConstant{reference->entity};
  else if ((literal && literal->duration == StorageDuration::Static) ||
           std::holds_alternative<StringLiteral>(expression.node))
    return AddressConstant{&expression};
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&expression.node))
    return evaluate_address_constant(*indirection->operand, layout);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&expression.node))
    return evaluate_designator(*access->operand, layout).transform([&](const AddressConstant &address) {
      return add_bytes(address, access->member->offset, layout);
    });
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

// The condition must be an arithmetic constant and the selected operand an address constant. Skip the other operand.
std::expected<AddressConstant, ConstantError> evaluate_selected_address(const ConditionalExpression &conditional,
                                                                        const DataLayout &layout) {
  const auto condition = evaluate_arithmetic_constant(*conditional.condition, layout);
  if (!condition) return initializer_error(condition.error());
  else return evaluate_address_constant(evaluated_operand(conditional, *condition), layout);
}

// Accept an address constant plus or minus an integer constant expression (C23 6.6p9). A binary expression of pointer
// type is always such a sum or difference. It moves the address by that many elements (C23 6.5.6p9), each the size of
// the pointee.
std::expected<AddressConstant, ConstantError> evaluate_offset_address(const Expression &expression,
                                                                      const BinaryExpression &additive,
                                                                      const DataLayout &layout) {
  const bool is_pointer_first = is_pointer(additive.lhs->type.type);
  const Expression &pointer = is_pointer_first ? *additive.lhs : *additive.rhs;
  const Expression &offset = is_pointer_first ? *additive.rhs : *additive.lhs;
  const auto address = evaluate_address_constant(pointer, layout);
  if (!address) return address;
  const auto index = evaluate_integer(offset);
  if (!index) return std::unexpected(index.error());
  const auto element_size = pointee_size(pointer.type.type, layout);
  if (!element_size) return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
  const u64 bytes = static_cast<u64>(as_signed(*index)) * *element_size;
  return add_bytes(*address, additive.op == expr::BinaryOp::Subtract ? -bytes : bytes, layout);
}

// Returns an rvalue of the given type, holding the value as an IntegerConstant or FloatingConstant.
Expression constant_of(const ArithmeticValue &value, TypeRef type, SourceSite site) {
  if (const auto *integer = std::get_if<IntegerValue>(&value))
    return {{type, {}}, ValueCategory::RValue, site, IntegerConstant{integer->bits}};
  else return {{type, {}}, ValueCategory::RValue, site, FloatingConstant{std::get<FloatingValue>(value).value}};
}

// Returns true if converting an arithmetic value to another type preserves the value (C23 6.7.1p5).
bool keeps_value(const ArithmeticValue &value, const ArithmeticValue &converted) {
  const auto *integer = std::get_if<IntegerValue>(&value);
  const auto *floating = std::get_if<FloatingValue>(&value);
  // A round trip restores the sign lost in an unsigned type, so test the range of an integer.
  if (const auto *target = std::get_if<IntegerValue>(&converted); integer && target)
    return fits(*integer, target->type);
  // A NaN is unequal to itself, so the comparison below fails. Every floating type represents a NaN.
  else if (floating && std::isnan(floating->value)) return std::holds_alternative<FloatingValue>(converted);
  const auto restored = convert_arithmetic(converted, integer ? integer->type : floating->type);
  return restored && *restored == value;
}

} // namespace

// Accept a named constant (null for a pointer, C23 6.6p9, 6.7.1p5), 'nullptr' (C23 6.6p11), '&', a decay, a converted
// integer constant expression or address constant, a pointer sum or difference, or a conditional with an address
// constant in the evaluated operand. Reject any other lvalue, since using it as a pointer reads an object (C23 6.6p12).
std::expected<AddressConstant, ConstantError> evaluate_address_constant(const Expression &outer,
                                                                        const DataLayout &layout) {
  const auto &expression = ignore_parens(outer);
  if (named_constant_initializer(expression)) return AddressConstant{};
  else if (expression.category != ValueCategory::RValue)
    return constant_error(ConstantErrorCode::NotConstantInitializer, outer);
  else if (std::holds_alternative<NullptrConstant>(expression.node)) return AddressConstant{};
  else if (const auto *address = std::get_if<AddressOfExpression>(&expression.node))
    return evaluate_designator(*address->operand, layout);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node)) {
    if (conversion->kind == ConversionKind::Decay) return evaluate_designator(*conversion->operand, layout);
    // A cast to a variably modified type evaluates a size at run time.
    else if (conversion->kind == ConversionKind::Explicit && is_variably_modified(expression.type.type))
      return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
    else if (is_integer(conversion->operand->type.type))
      return evaluate_integer(*conversion->operand).transform([&](IntegerValue value) {
        return integer_address(value, layout);
      });
    else return evaluate_address_constant(*conversion->operand, layout);
  } else if (const auto *additive = std::get_if<BinaryExpression>(&expression.node))
    return evaluate_offset_address(expression, *additive, layout);
  else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return evaluate_selected_address(*conditional, layout);
  else return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
}

std::expected<IntegerValue, ConstantError> evaluate_pointer_difference(const Expression &expression,
                                                                       const DataLayout &layout) {
  const auto &difference = std::get<BinaryExpression>(expression.node);
  const auto lhs = evaluate_address_constant(*difference.lhs, layout);
  if (!lhs) return std::unexpected(lhs.error());
  const auto rhs = evaluate_address_constant(*difference.rhs, layout);
  if (!rhs) return std::unexpected(rhs.error());
  const i64 element_size = static_cast<i64>(pointee_size(difference.lhs->type.type, layout).value_or(0));
  const TypeRef type = expression.type.type;
  const i64 bytes = as_signed({wrap_to_pointer(lhs->offset - rhs->offset, layout), type});
  if (lhs->base != rhs->base || element_size == 0 || bytes % element_size != 0)
    return constant_error(ConstantErrorCode::NotConstantInitializer, expression);
  else return IntegerValue{static_cast<u64>(bytes / element_size), type};
}

std::expected<Initializer, ConstantError> evaluate_named_constant_initializer(const Expression &expression,
                                                                              TypeRef type, const DataLayout &layout) {
  // Test the value before conversion, so look through an implicit conversion added by convert_for_assignment.
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  const auto &initializer =
      conversion && conversion->kind == ConversionKind::Implicit ? *conversion->operand : expression;
  if (is_pointer(type)) {
    if (is_null_pointer_constant(initializer)) return initializer;
    else return constant_error(ConstantErrorCode::NotNullPointerConstant, initializer);
  } else if (is_nullptr_t(type) || is_record(type)) {
    if (const auto checked = check_constant_initializer(initializer, layout); !checked)
      return std::unexpected(checked.error());
    else return initializer;
  }
  const auto value = evaluate_arithmetic_constant(initializer, layout);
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

std::expected<void, ConstantError> check_constant_initializer(const Expression &initializer, const DataLayout &layout) {
  if (is_pointer(initializer.type.type) || is_nullptr_t(initializer.type.type))
    return evaluate_address_constant(initializer, layout).transform([](const AddressConstant &) {});
  // A _Bool initialized from a pointer or nullptr_t requires an address constant, since initialization converts as
  // assignment does (C23 6.5.16.1p1, 6.6p9, 6.7.10p12).
  else if (const auto *operand = converted_pointer_or_nullptr(initializer))
    return evaluate_address_constant(*operand, layout).transform([](const AddressConstant &) {});
  else if (is_record(initializer.type.type)) return check_record_constant(initializer);
  else return check_arithmetic(initializer, layout);
}

} // namespace pepp::tc::c
