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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#pragma once

#include <optional>
#include <string_view>
#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/value_class.hpp"
#include "core/integers.h"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

// An operation of the IL.
enum class Op : u8 {
  Add,
  Sub,
  Neg,
  Div,
  Rem,
  Udiv,
  Urem,
  Mul,
  And,
  Or,
  Xor,
  Sar,
  Shr,
  Shl,
  Load,
  Copy,
  // Compares two values using the predicate and data type of the Operation.
  Cmp,
  // Writes a value of the Operation's data type to memory. With no result, the instruction's class is I16.
  Store,
  // Widens a value of the Operation's data type to the instruction's class. Signed extends by sign, Unsigned by zero,
  // and Float converts to the wider floating-point class.
  Ext,
  // Narrows a floating-point value of the Operation's data type to the instruction's class.
  Trunc,
  // Converts an integer of the Operation's data type to the instruction's floating-point class.
  Itof,
  // Converts a floating-point value of the Operation's data type to a signed integer of the instruction's class.
  Ftosi,
  // Converts a floating-point value of the Operation's data type to an unsigned integer of the instruction's class.
  Ftoui,
  // Reinterprets the bits of the operand as the instruction's class. The operand's class has the same width, in the
  // other of integer and floating-point.
  Bitcast,
  // Allocates the number of bytes of stack memory given by the operand, at the Operation's alignment, and yields the
  // address.
  Alloc,
  // Fetches the next variadic argument from the argument list pointed to by the operand.
  Vaarg,
  // Initializes the argument list pointed to by the operand. With no result, the instruction's class is I16.
  Vastart,
  // Sets the source line and column of the following instructions, as given by the operands. With no result, the
  // instruction's class is I16.
  Dbgloc,
};

// The constraint on one operand, selected by the class of the instruction.
enum class OperandKind : u8 {
  // The operation rejects the instruction class.
  Invalid,
  // The operation takes no operand in this position.
  None,
  // The pointer class of the layout.
  Pointer,
  // The class of the data type of the operation.
  Typed,
  // The class of the data type of the operation, promoted to I16 if narrower.
  Promoted,
  I16,
  I32,
  I64,
  F32,
  F64,
};

struct OpFlags {
  bool can_fold = false;
  // Set if the second operand can be a value (0, or 1 if identity_is_one) that leaves the first unchanged.
  bool has_identity = false;
  // Selects 1 instead of 0 as the identity.
  bool identity_is_one = false;
  bool commutative = false;
  bool associative = false;
  bool idempotent = false;
  // Global code motion must leave the operation in its block.
  bool pinned = false;
};

// How the instruction's class compares with the pointer class of the layout or with the width of the operation's data
// type. Every constraint but Any and Pointer also requires the class and type to be both integer or both
// floating-point. If the operation has no data type, every constraint but Pointer accepts any class its operand table
// allows.
enum class ResultConstraint : u8 {
  // No comparison.
  Any,
  // The class is at least as wide as the type.
  WiderOrEqual,
  // The class is wider than the type.
  Wider,
  // The class is narrower than the type.
  Narrower,
  // The class is the one the layout uses for pointers.
  Pointer,
};

// The values held in Operation::properties.
enum class OperationFormat : u8 {
  None,
  Type,
  // A predicate and a data type.
  Compare,
  Alignment,
};

constexpr bool has_type(OperationFormat format) noexcept {
  return format == OperationFormat::Type || format == OperationFormat::Compare;
}

struct OpInfo {
  Op op;
  std::string_view name;
  // The operand constraint, selected by the class of the instruction.
  ClassTable<OperandKind> first_operand;
  ClassTable<OperandKind> second_operand;
  OpFlags flags;
  OperationFormat format = OperationFormat::None;
  // The encodings the operation accepts. Empty if it takes no data type.
  Encoding encodings = Encoding{};
  ResultConstraint result_constraint = ResultConstraint::Any;
  // The data type may be omitted.
  bool type_optional = false;
};

// Returns the table entry for an operation.
const OpInfo &op_info(Op op) noexcept;

// Returns the class selected by an operand constraint, or nullopt for Invalid and None. Pointer takes its class from
// the layout, and Typed and Promoted from the data type. Each gives nullopt if that source has no class.
std::optional<ValueClass> operand_class(OperandKind kind, const c::DataLayout &layout, DataType type) noexcept;

} // namespace pepp::tc::ssa
