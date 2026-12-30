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

#include <array>
#include <optional>
#include "core/compile/ir_tac/ins.hpp"
#include "core/compile/ir_tac/operation.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

// Appends the code computing an rvalue of integer, pointer, void or record type, and returns the Ref holding it. The
// Ref is null for void, and holds the address of a record.
tac::Ref lower_expression(FunctionState &state, const Expression &expression);

// Returns the Ref of a value, loading a scalar lvalue (C23 6.3.2.1p2). A record or array needs lower_any_expression().
tac::Ref lower_lvalue_conversion(FunctionState &state, const Expression &operand);

// Returns the address of a record expression's value. An lvalue yields its own address, not that of a copy. The memory
// of a call's result or a va_arg is aligned to at most max_align.
tac::Ref lower_record_value(FunctionState &state, const Expression &expression);

// Returns the Ref of a scalar's value, the null Ref for void, or the address of a record, function or discarded array
// lvalue.
tac::Ref lower_any_expression(FunctionState &state, const Expression &expression);

tac::Ref symbol_address(FunctionState &state, bts::StringID symbol);

LowerError unimplemented(const Expression &expression);

// Appends an addition of a constant byte offset to an address, and returns its Ref. An offset of 0 appends nothing.
tac::Ref append_offset_address(FunctionState &state, tac::Ref base, u64 offset);

// Returns the instructions rounding an address up to a multiple of an alignment. The last one defines the result.
std::array<tac::Ins, 2> create_align_up(FunctionState &state, tac::Ref address, u32 alignment);

// Appends a copy of a record or array with its padding (C23 6.2.6.1p7), given the destination's type. Callers must read
// a volatile source with lower_record_value.
void append_aggregate_copy(FunctionState &state, tac::Ref source, tac::Ref destination, QualifiedType type,
                           SourceSite site);

// Appends a copy of a record expression into the object at an address.
void lower_record_initializer(FunctionState &state, const Expression &initializer, tac::Ref destination,
                              QualifiedType type);

// The object designated by an lvalue (C23 6.3.2.1p1).
struct LValue {
  // For a bit-field, the address loaded and stored by its first access.
  tac::Ref address;
  // For a bit-field, the access of its declared type.
  ObjectAccess access;
  tac::MemFlags flags;
  // Empty unless the object is a bit-field.
  std::vector<BitFieldAccess> bit_field_accesses = {};
};

// Appends the computation of a scalar lvalue's address.
LValue lower_lvalue(FunctionState &state, const Expression &lvalue);

// Returns the Ref of a load from the object designated by an lvalue.
tac::Ref append_load(FunctionState &state, const LValue &lvalue);

// Appends a Store to an lvalue. Returns the stored value, which a bit-field truncates to its width.
tac::Ref append_store(FunctionState &state, tac::Ref value, const LValue &target);

} // namespace pepp::tc::c
