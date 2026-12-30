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

#include <algorithm>
#include <span>
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/ref.hpp"

namespace pepp::tc::tac {

// StructArgument, written byval in the IL, passes an aggregate by value. The callee receives the address of its own
// copy.
enum class ArgumentPurpose : u8 { Normal, StructArgument };

// The type of one parameter or result.
struct AbiParam {
  // A parameter's temporary has class promoted_class(type). If a Signed or Unsigned type is narrower than that class,
  // the caller must extend each argument to the class, and the callee the result. Bits above a narrower Bits type are
  // unspecified.
  DataType type;
  ArgumentPurpose purpose = ArgumentPurpose::Normal;
  // Null for a non-aggregate. For an aggregate, the data type is the signless integer type as wide as a pointer.
  TypeID aggregate;

  bool is_byval() const noexcept { return purpose == ArgumentPurpose::StructArgument; }
  bool operator==(const AbiParam &) const = default;
};

struct Signature {
  std::span<AbiParam> params;
  // The type has zero bits if the function returns no value.
  AbiParam result;
  bool variadic = false;
  // The count of trailing params left unnamed by a variadic callee. 0 except at a call.
  u32 unnamed_params = 0;
};

inline bool same_signature(const Signature &lhs, const Signature &rhs) {
  return lhs.variadic == rhs.variadic && lhs.unnamed_params == rhs.unnamed_params && lhs.result == rhs.result &&
         std::ranges::equal(lhs.params, rhs.params);
}

} // namespace pepp::tc::tac
