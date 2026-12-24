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

#include <array>
#include <optional>
#include <string_view>
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/value_class.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"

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
  // Sar, Shr and Shl are undefined for a count of at least the width of the class.
  Sar,
  Shr,
  Shl,
  // Reads memory. The data type is the size of the memory location, and the load extends the value by its signedness.
  // An untyped load reads a whole value of its class.
  Load,
  Copy,
  // Compares two values using the predicate and data type of the Operation.
  Cmp,
  // Writes a value of the Operation's data type to memory.
  Store,
  // Widens a value of the Operation's data type to the instruction's class. Signed extends by sign, Unsigned by zero,
  // and Float converts to the wider floating-point class.
  Ext,
  // Narrows a value of the Operation's data type to the instruction's class. Keeps the low bits of an integer, and
  // converts a floating-point value.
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
  // Copies the Operation's size in bytes from the address in the first operand to the address in the second. The
  // regions are disjoint or equal.
  Blit,
  // Fetches the next variadic argument from the argument list pointed to by the operand.
  Vaarg,
  // Initializes the argument list pointed to by the operand.
  Vastart,
  // Calls the function pointed to by the first operand. The second operand is a call site, which lists the arguments
  // and the callee's signature. If the callee returns an aggregate, the result points to it.
  Call,
  // Does nothing. A pass that deletes an instruction overwrites it with a Nop, because erasing shifts the InsSite of
  // every later instruction.
  Nop,
};

// The constraint on the class of one operand.
enum class OperandConstraint : u8 {
  // The operand is absent.
  None,
  // A call site has no class.
  CallSite,
  // The pointer class of the layout.
  Pointer,
  // The class of the data type of the operation.
  Typed,
  // The class of the data type of the operation. An integer type narrower than int takes the class of int.
  Promoted,
  // The class of the instruction.
  SameAsResult,
  // The class as wide as the instruction's, in the other of integer and floating-point.
  SameSizeAsResult,
  // The class of int.
  Int,
};

// How the instruction's class compares with the pointer class of the layout or with the width of the operation's data
// type. Every constraint but Any and Pointer also requires the class and type to be both integer or both
// floating-point. If the operation has no data type, every constraint but Pointer accepts any class in
// OpInfo::result_classes.
enum class ResultConstraint : u8 {
  // No comparison.
  Any,
  // The class is wider than the type.
  Wider,
  // The class is narrower than the type.
  Narrower,
  // The class is the one the layout uses for pointers.
  Pointer,
};

// The constraint on the number of results of an instruction.
enum class ResultCount : u8 {
  ZeroResults,
  OneResult,
  // Zero or one, since a call may discard its result.
  VariadicResults,
};

// The values held in Operation::properties.
enum class OperationFormat : u8 {
  None,
  Type,
  // A predicate and a data type.
  Compare,
  Alignment,
  // A byte count.
  Size,
  // A data type and memory flags.
  Memory,
};

constexpr bool has_type(OperationFormat format) noexcept {
  return format == OperationFormat::Type || format == OperationFormat::Compare || format == OperationFormat::Memory;
}

struct OpInfo {
  Op op;
  std::string_view name;
  // The classes allowed for a result of the operation. Empty for ResultCount::ZeroResults.
  ClassSet result_classes;
  OperandConstraint first_operand;
  OperandConstraint second_operand;
  OperationFormat format = OperationFormat::None;
  // The encodings accepted by the operation. Empty if it takes no data type.
  Encoding encodings = Encoding{};
  ResultConstraint result_constraint = ResultConstraint::Any;
  ResultCount result_count = ResultCount::OneResult;
  // The data type may be omitted.
  bool type_optional = false;
  // Code motion must keep every instruction of this operation in its block and in order among pinned instructions.
  // is_pinned() also returns true for a division, remainder or shift that may trap.
  bool pinned = false;
  // is_commutative() also returns true for an eq, ne, o or uo cmp.
  bool commutative = false;
  // An integer instruction yields its first operand if its second operand equals this value.
  std::optional<i64> identity{};
  // An integer instruction with two equal operands yields that operand.
  bool idempotent = false;
  // Integer (x op y) op z equals x op (y op z). We leave mul unset, since rewriting x * 3 * 4 as x * 12 replaces a
  // shift with a second runtime call if x * 3 has another use.
  bool associative = false;

  // Returns the constraints on the two operands, in order.
  constexpr std::array<OperandConstraint, 2> operand_constraints() const noexcept {
    return {first_operand, second_operand};
  }
};

// Returns the table entry for an operation.
const OpInfo &op_info(Op op) noexcept;
// Returns the operation with the given name, or nullopt if there is none.
std::optional<Op> find_op(std::string_view name) noexcept;

// Returns the operand class required by the constraint in an instruction of the given class. Returns nullopt for None
// and CallSite, or if the layout, data type or instruction class yields no operand class (e.g., SameSizeAsResult in
// I16). Call accepts_class() to check the instruction class.
std::optional<ValueClass> operand_class(OperandConstraint constraint, ValueClass cls, const DataLayout &layout,
                                        DataType type) noexcept;

} // namespace pepp::tc::ssa
