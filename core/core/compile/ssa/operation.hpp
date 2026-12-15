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

// An Op specialized by a predicate and data type. Fields the Op does not use keep their defaults.
struct Operation {
  Op op;
  Predicate predicate = Predicate::None;
  DataType type;

  constexpr Operation(Op op, Predicate predicate = Predicate::None, DataType type = {}) noexcept
      : op(op), predicate(predicate), type(type) {}
  constexpr Operation(Op op, DataType type) noexcept : op(op), type(type) {}
  bool operator==(const Operation &) const = default;
};

// Returns the flags of an operation. For Cmp they come from the predicate and data type, and are empty if the predicate
// does not apply to the data type. Use this instead of op_info(...).flags, which holds none for Cmp.
OpFlags flags(const Operation &operation) noexcept;

// Returns true if an instruction of the operation may have the class. An instruction's class is its result class, or
// I16 if it has no result. A Load with a data type also rejects a floating-point class and a class narrower than the
// type.
bool accepts_class(const Operation &operation, ValueClass cls) noexcept;

} // namespace pepp::tc::ssa
