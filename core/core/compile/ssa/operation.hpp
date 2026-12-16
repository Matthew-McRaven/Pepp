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

#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/op.hpp"
#include "core/compile/ssa/predicate.hpp"

namespace pepp::tc::ssa {

// An Op specialized by a predicate, data type and alignment. Fields the Op does not use keep their defaults.
struct Operation {
  Op op;
  Predicate predicate = Predicate::None;
  DataType type;
  // In bytes. 0 if the Op does not use an alignment.
  u8 alignment = 0;

  constexpr Operation(Op op, Predicate predicate = Predicate::None, DataType type = {}) noexcept
      : op(op), predicate(predicate), type(type) {}
  constexpr Operation(Op op, DataType type, u8 alignment = 0) noexcept : op(op), type(type), alignment(alignment) {}
  bool operator==(const Operation &) const = default;
};

// Returns the flags of an operation. For Cmp they come from the predicate and data type, and are empty if the predicate
// does not apply to the data type. Use this instead of op_info(...).flags, which holds none for Cmp.
OpFlags flags(const Operation &operation) noexcept;

// Returns true if an instruction of the operation may have the class. An instruction's class is its result class, or
// I16 if it has no result. If the operation has a data type, the class must also be integer for an integer type and
// floating-point for a float type, and must satisfy the width comparison of the result constraint. A Pointer
// constraint instead requires the pointer class of the layout.
bool accepts_class(const Operation &operation, ValueClass cls, const c::DataLayout &layout) noexcept;

// Returns true if the operation accepts the encoding of the data type. If the type is missing, returns true only if the
// operation takes no type or may omit it.
bool accepts_type(const Operation &operation) noexcept;

} // namespace pepp::tc::ssa
