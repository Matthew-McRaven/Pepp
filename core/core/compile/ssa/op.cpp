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
#include "core/macros.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::ssa {

namespace {
using enum OperandConstraint;
using namespace bits;
constexpr ClassSet all_classes{.i16 = true, .i32 = true, .i64 = true, .f32 = true, .f64 = true};
constexpr ClassSet integer_classes{.i16 = true, .i32 = true, .i64 = true};
constexpr ClassSet float_classes{.f32 = true, .f64 = true};
constexpr ClassSet i16_only{.i16 = true};
// Ext rejects F32, the narrowest floating-point class.
constexpr ClassSet all_but_f32{.i16 = true, .i32 = true, .i64 = true, .f64 = true};
// No operand is wider than I64 or F64, so a Trunc cannot yield either.
constexpr ClassSet all_but_i64_f64{.i16 = true, .i32 = true, .f32 = true};
// Bitcast rejects I16, which is narrower than every floating-point class.
constexpr ClassSet all_but_i16{.i32 = true, .i64 = true, .f32 = true, .f64 = true};

// Indexed by Op.
constexpr std::array table{
    OpInfo{Op::Add,
           "add",
           all_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true}},
    OpInfo{Op::Sub, "sub", all_classes, SameAsResult, SameAsResult, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Neg, "neg", all_classes, SameAsResult, None, {.can_fold = true}},
    OpInfo{Op::Div,
           "div",
           all_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .identity_is_one = true}},
    OpInfo{Op::Rem, "rem", integer_classes, SameAsResult, SameAsResult, {.can_fold = true}},
    OpInfo{Op::Udiv,
           "udiv",
           integer_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .identity_is_one = true}},
    OpInfo{Op::Urem, "urem", integer_classes, SameAsResult, SameAsResult, {.can_fold = true}},
    OpInfo{Op::Mul,
           "mul",
           all_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .identity_is_one = true, .commutative = true}},
    OpInfo{Op::And,
           "and",
           integer_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .commutative = true, .associative = true, .idempotent = true}},
    OpInfo{Op::Or,
           "or",
           integer_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true, .idempotent = true}},
    OpInfo{Op::Xor,
           "xor",
           integer_classes,
           SameAsResult,
           SameAsResult,
           {.can_fold = true, .has_identity = true, .commutative = true, .associative = true}},
    OpInfo{Op::Sar, "sar", integer_classes, SameAsResult, Int, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Shr, "shr", integer_classes, SameAsResult, Int, {.can_fold = true, .has_identity = true}},
    OpInfo{Op::Shl, "shl", integer_classes, SameAsResult, Int, {.can_fold = true, .has_identity = true}},
    // A load omits the data type to read a whole value (e.g., a float). A typed load always extends.
    OpInfo{Op::Load,
           "load",
           all_classes,
           Pointer,
           None,
           {.pinned = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned,
           ResultConstraint::Wider,
           ResultCount::OneResult,
           true},
    OpInfo{Op::Copy, "copy", all_classes, SameAsResult, None, {}},
    // Call flags(Operation), because the predicate and data type select the flags.
    OpInfo{Op::Cmp,
           "cmp",
           integer_classes,
           Typed,
           Typed,
           {},
           OperationFormat::Compare,
           Encoding::Bits | Encoding::Float},
    OpInfo{Op::Store,
           "store",
           i16_only,
           Promoted,
           Pointer,
           {.pinned = true},
           OperationFormat::Type,
           Encoding::Bits | Encoding::Float,
           ResultConstraint::Any,
           ResultCount::ZeroResults},
    OpInfo{Op::Ext,
           "ext",
           all_but_f32,
           Promoted,
           None,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned | Encoding::Float,
           ResultConstraint::Wider},
    OpInfo{Op::Trunc,
           "trunc",
           all_but_i64_f64,
           Typed,
           None,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Bits | Encoding::Float,
           ResultConstraint::Narrower},
    OpInfo{Op::Itof,
           "itof",
           float_classes,
           Typed,
           None,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Signed | Encoding::Unsigned},
    OpInfo{Op::Ftosi,
           "ftosi",
           integer_classes,
           Typed,
           None,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Float},
    OpInfo{Op::Ftoui,
           "ftoui",
           integer_classes,
           Typed,
           None,
           {.can_fold = true},
           OperationFormat::Type,
           Encoding::Float},
    OpInfo{Op::Bitcast, "bitcast", all_but_i16, SameSizeAsResult, None, {.can_fold = true}},
    OpInfo{Op::Alloc,
           "alloc",
           all_classes,
           Pointer,
           None,
           {.pinned = true},
           OperationFormat::Alignment,
           Encoding{},
           ResultConstraint::Pointer},
    OpInfo{Op::Vaarg, "vaarg", all_classes, Pointer, None, {.pinned = true}},
    OpInfo{Op::Vastart,
           "vastart",
           i16_only,
           Pointer,
           None,
           {.pinned = true},
           OperationFormat::None,
           Encoding{},
           ResultConstraint::Any,
           ResultCount::ZeroResults},
    OpInfo{Op::Call,
           "call",
           all_classes,
           Pointer,
           CallSite,
           {.pinned = true},
           OperationFormat::None,
           Encoding{},
           ResultConstraint::Any,
           ResultCount::VariadicResults},
    OpInfo{Op::Nop,
           "nop",
           i16_only,
           None,
           None,
           {},
           OperationFormat::None,
           Encoding{},
           ResultConstraint::Any,
           ResultCount::ZeroResults},
};

static_assert(bits::in_enum_order(table, &OpInfo::op));
static_assert(table.size() == std::to_underlying(Op::Nop) + 1u);
static_assert(std::ranges::all_of(table, [](const OpInfo &row) {
  return none(row.encodings) || has_type(row.format);
}));
} // namespace

const OpInfo &op_info(Op op) noexcept { return table[std::to_underlying(op)]; }

std::optional<Op> find_op(std::string_view name) noexcept {
  const auto it = std::ranges::find(table, name, &OpInfo::name);
  if (it == table.end()) return std::nullopt;
  return it->op;
}

std::optional<ValueClass> operand_class(OperandConstraint constraint, ValueClass cls, const c::DataLayout &layout,
                                        DataType type) noexcept {
  switch (constraint) {
  case OperandConstraint::None: [[fallthrough]];
  case OperandConstraint::CallSite: return std::nullopt;
  case OperandConstraint::Pointer: return pointer_class(layout);
  case OperandConstraint::Typed: return value_class(type);
  case OperandConstraint::Promoted: return promoted_class(type, layout);
  case OperandConstraint::SameAsResult: return cls;
  case OperandConstraint::SameSizeAsResult:
    return value_class({is_integer(cls) ? Encoding::Float : Encoding::Bits, static_cast<u8>(8 * size_of(cls))});
  case OperandConstraint::Int: return integer_class(layout, c::IntKind::Int);
  }
  PEPP_UNREACHABLE();
}

} // namespace pepp::tc::ssa
