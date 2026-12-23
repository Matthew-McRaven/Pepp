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
#include "core/compile/ir_ssa/operation.hpp"
#include "core/compile/ir_ssa/ref.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

// Places the instructions computing an rvalue of integer, pointer or void type, and returns the Ref holding the result,
// or the null Ref for void. For a record assignment, call or comma operation, the Ref holds the address of the record.
// Returns Unimplemented for a construct not lowered yet.
std::expected<ssa::Ref, Unimplemented> lower_expression(FunctionState &state, const Expression &expression);

// Returns the Ref of an expression's value, placing the instructions that compute it. Loads an unconverted scalar
// lvalue (C23 6.3.2.1p2). Returns Unimplemented for a record or array lvalue and for a bit-field.
std::expected<ssa::Ref, Unimplemented> lower_operand(FunctionState &state, const Expression &operand);

// Returns the address of the record an expression evaluates to, as RValue::getAggregate holds it in Clang. An lvalue
// yields its own address, a record assignment the address of its left operand (C23 6.5.16p3), a call the address of the
// record it returns, a comma operation the address of its right operand (C23 6.5.17p2), and a record member of a record
// rvalue (e.g., f().s) an address within the rvalue. Returns Unimplemented for any other record expression and for a
// volatile record.
std::expected<ssa::Ref, Unimplemented> lower_record_value(FunctionState &state, const Expression &expression);

// Returns the Ref of a scalar's value, the null Ref for void or the address of a record, after EmitAnyExpr in Clang.
// For a discarded array lvalue, the Ref holds the address of the first element (C23 6.3.2.1p3). Returns Unimplemented
// for a construct not lowered yet.
std::expected<ssa::Ref, Unimplemented> lower_any_expression(FunctionState &state, const Expression &expression);

// Places an addition of a constant byte offset to an address, and returns its Ref. An offset of 0 places nothing.
ssa::Ref place_offset_address(FunctionState &state, ssa::Ref base, u64 offset);

// Places a blit copying a record or array, after EmitAggregateCopy in Clang. Returns Unimplemented for a volatile type,
// since a blit has no flags, and for a type with no layout or of 2^24 bytes or more.
std::expected<void, Unimplemented> place_aggregate_copy(FunctionState &state, ssa::Ref source, ssa::Ref destination,
                                                        QualifiedType type, SourceSite site);

// Places a copy of a record expression into the object at an address, after EmitAggExpr in Clang. Returns Unimplemented
// if lower_record_value rejects the expression, or if the record is volatile, has no layout or takes 2^24 bytes or
// more.
std::expected<void, Unimplemented> lower_record_initializer(FunctionState &state, const Expression &initializer,
                                                            ssa::Ref destination, QualifiedType type);

// The object designated by an lvalue (C23 6.3.2.1p1).
struct LValue {
  ssa::Ref address;
  ObjectAccess access;
  ssa::MemFlags flags;
};

// Places a Store of a value to the object designated by an lvalue, with the size and flags of the access.
void place_store(FunctionState &state, ssa::Ref value, const LValue &target);

} // namespace pepp::tc::c
