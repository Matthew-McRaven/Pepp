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
#include "core/compile/ssa/ref.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

// Places the instructions computing an rvalue of integer, pointer or void type, and returns the Ref holding the result,
// or the null Ref for void. Returns Unimplemented for a construct not lowered yet.
std::expected<ssa::Ref, Unimplemented> lower_expression(FunctionState &state, const Expression &expression);

// Returns the Ref of an expression's value, placing the instructions that compute it. Loads an unconverted identifier
// lvalue from its slot (C23 6.3.2.1p2). Returns Unimplemented for any other lvalue.
std::expected<ssa::Ref, Unimplemented> lower_operand(FunctionState &state, const Expression &operand);

// Places a Store of a value to an address, at the size of the object accessed.
void place_store(FunctionState &state, ssa::Ref value, ssa::Ref address, const ObjectAccess &access);

} // namespace pepp::tc::c
