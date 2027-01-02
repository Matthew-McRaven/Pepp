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
#pragma once
#include <expected>
#include <variant>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/expression.hpp"

namespace pepp::tc::c {

// Returns a constant expression of the type for an arithmetic 'constexpr' object, or the checked initializer for a
// pointer, nullptr_t, structure or union (C23 6.6p7). Returns an error for an initializer rejected by C23 6.7.1p5
// (e.g., a value not exactly representable in the type). Callers must pass the initializer converted to the type.
std::expected<Initializer, ConstantError> evaluate_named_constant_initializer(const Expression &expression,
                                                                              TypeRef type, const DataLayout &layout);

// The object or function entity, or the string or compound literal expression, that an address constant is offset from.
// Empty for a converted integer constant and for a null pointer.
using LValueBase = std::variant<std::monostate, EntityID, const Expression *>;

// The value of an address constant (C23 6.6p9).
struct AddressConstant {
  LValueBase base;
  // In bytes from the base, or from address zero if there is none. Always less than 2^(8 * pointer size).
  u64 offset = 0;
  bool operator==(const AddressConstant &) const = default;
};

// Returns the base and byte offset of an address constant (C23 6.6p9, p11, p12), or the reason the expression is not
// one. Callers must pass an expression of pointer or nullptr_t type.
std::expected<AddressConstant, ConstantError> evaluate_address_constant(const Expression &expression,
                                                                        const DataLayout &layout);

// Returns the operand of an implicit conversion from a pointer or nullptr_t, or null for any other expression. Aside
// from pointer and nullptr_t initializers, only a _Bool initializer holds such a conversion (C23 6.5.16.1p1).
const Expression *converted_pointer_or_nullptr(const Expression &expression) noexcept;

// Returns the number of elements between two address constants with the same base (C23 6.5.6p10). Returns an error for
// different bases or a fraction of an element. Callers must pass a '-' with two pointer operands.
std::expected<IntegerValue, ConstantError> evaluate_pointer_difference(const Expression &expression,
                                                                       const DataLayout &layout);

// Check that the initializer of a static or 'constexpr' object is a constant expression (C23 6.7.10p5).
std::expected<void, ConstantError> check_constant_initializer(const Expression &initializer, const DataLayout &layout);

} // namespace pepp::tc::c
