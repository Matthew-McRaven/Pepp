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

#include "core/compile/ssa/op.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::ssa {

namespace {
using enum OperandKind;
using namespace bits;
constexpr ClassTable<OperandKind> same_class{I16, I32, I64, F32, F64};
constexpr ClassTable<OperandKind> same_integer{I16, I32, I64, Invalid, Invalid};
constexpr ClassTable<OperandKind> shift_count{I16, I16, I16, Invalid, Invalid};
constexpr ClassTable<OperandKind> pointer_operand{Pointer, Pointer, Pointer, Pointer, Pointer};
constexpr ClassTable<OperandKind> no_operand{None, None, None, None, None};
constexpr ClassTable<OperandKind> typed_operand{Typed, Typed, Typed, Invalid, Invalid};
// An operation with no result carries I16, so only that column is valid.
constexpr ClassTable<OperandKind> promoted_operand_i16{Promoted, Invalid, Invalid, Invalid, Invalid};
constexpr ClassTable<OperandKind> pointer_operand_i16{Pointer, Invalid, Invalid, Invalid, Invalid};
constexpr ClassTable<OperandKind> i32_operand_i16{I32, Invalid, Invalid, Invalid, Invalid};
// Invalid where no data type can meet the result constraint (e.g., no float type is narrower than F32).
constexpr ClassTable<OperandKind> promoted_operand{Promoted, Promoted, Promoted, Invalid, Promoted};
constexpr ClassTable<OperandKind> typed_operand_f32{Invalid, Invalid, Invalid, Typed, Invalid};
constexpr ClassTable<OperandKind> typed_operand_float{Invalid, Invalid, Invalid, Typed, Typed};
// Maps each class to the class of the same width in the other of integer and floating-point. I16 has no
// floating-point counterpart.
constexpr ClassTable<OperandKind> other_domain_operand{Invalid, F32, F64, I32, I64};

// Indexed by Op.
constexpr std::array table{
    OpInfo{Op::Add,
           "add",
           same_class,
           same_class,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true}},
    OpInfo{Op::Sub, "sub", same_class, same_class, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Neg, "neg", same_class, no_operand, {.can_fold = true}},
    OpInfo{Op::Div, "div", same_class, same_class, {.can_fold = true, .has_identity = true, .identity_is_one = true}},
    OpInfo{Op::Rem, "rem", same_integer, same_integer, {.can_fold = true}},
    OpInfo{Op::Udiv,
           "udiv",
           same_integer,
           same_integer,
           {.can_fold = true, .has_identity = true, .identity_is_one = true}},
    OpInfo{Op::Urem, "urem", same_integer, same_integer, {.can_fold = true}},
    OpInfo{Op::Mul,
           "mul",
           same_class,
           same_class,
           {.can_fold = true, .has_identity = true, .identity_is_one = true, .commutative = true}},
    OpInfo{Op::And,
           "and",
           same_integer,
           same_integer,
           {.can_fold = true, .commutative = true, .associative = true, .idempotent = true}},
    OpInfo{Op::Or,
           "or",
           same_integer,
           same_integer,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true, .idempotent = true}},
    OpInfo{Op::Xor,
           "xor",
           same_integer,
           same_integer,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true}},
    OpInfo{Op::Sar, "sar", same_integer, shift_count, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Shr, "shr", same_integer, shift_count, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Shl, "shl", same_integer, shift_count, {.can_fold = true, .has_identity = true}},
    // A float load omits the data type.
    OpInfo{Op::Load,
           "load",
           pointer_operand,
           no_operand,
           {.pinned = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned,
           ResultConstraint::WiderOrEqual,
           true},
    OpInfo{Op::Copy, "copy", same_class, no_operand, {}},
    // The text form appends a predicate and data type to the name. Call flags(Operation), since both select the flags.
    OpInfo{Op::Cmp,
           "c",
           typed_operand,
           typed_operand,
           {},
           OperationFormat::Compare,
           Encoding::Bits | Encoding::Float},
    OpInfo{Op::Store,
           "store",
           promoted_operand_i16,
           pointer_operand_i16,
           {.pinned = true},
           OperationFormat::Type,
           Encoding::Bits | Encoding::Float},
    OpInfo{Op::Ext,
           "ext",
           promoted_operand,
           no_operand,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned | Encoding::Float,
           ResultConstraint::Wider},
    OpInfo{Op::Trunc,
           "trunc",
           typed_operand_f32,
           no_operand,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Float,
           ResultConstraint::Narrower},
    OpInfo{Op::Itof,
           "itof",
           typed_operand_float,
           no_operand,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned},
    OpInfo{Op::Ftosi,
           "ftosi",
           typed_operand,
           no_operand,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Float},
    OpInfo{Op::Ftoui,
           "ftoui",
           typed_operand,
           no_operand,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Float},
    OpInfo{Op::Bitcast, "bitcast", other_domain_operand, no_operand, {.can_fold = true}},
    OpInfo{Op::Alloc,
           "alloc",
           pointer_operand,
           no_operand,
           {.pinned = true},
           OperationFormat::Alignment,
           Encoding{},
           ResultConstraint::Pointer},
    OpInfo{Op::Vaarg, "vaarg", pointer_operand, no_operand, {.pinned = true}},
    OpInfo{Op::Vastart, "vastart", pointer_operand_i16, no_operand, {.pinned = true}},
    OpInfo{Op::Dbgloc, "dbgloc", i32_operand_i16, i32_operand_i16, {.pinned = true}},
};

static_assert(bits::in_enum_order(table, &OpInfo::op));
static_assert(table.size() == std::to_underlying(Op::Dbgloc) + 1u);
static_assert(std::ranges::all_of(table, [](const OpInfo &row) {
  return none(row.encodings) || has_type(row.format);
}));
} // namespace

const OpInfo &op_info(Op op) noexcept { return table[std::to_underlying(op)]; }

std::optional<ValueClass> operand_class(OperandKind kind, const c::DataLayout &layout, DataType type) noexcept {
  switch (kind) {
  case OperandKind::Invalid:
  case OperandKind::None: return std::nullopt;
  case OperandKind::Pointer: return pointer_class(layout);
  case OperandKind::Typed: return value_class(type);
  case OperandKind::Promoted: return promoted_class(type);
  case OperandKind::I16: return ValueClass::I16;
  case OperandKind::I32: return ValueClass::I32;
  case OperandKind::I64: return ValueClass::I64;
  case OperandKind::F32: return ValueClass::F32;
  case OperandKind::F64: return ValueClass::F64;
  }
  return std::nullopt;
}

} // namespace pepp::tc::ssa
