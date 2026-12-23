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

#include <span>
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/ref.hpp"

namespace pepp::tc::ssa {

// How a parameter receives its argument, after Cranelift's ArgumentPurpose. StructArgument, LLVM's byval, passes an
// aggregate by value through a pointer to it. The callee receives the address of its own copy.
enum class ArgumentPurpose : u8 { Normal, StructArgument };

// The type of one parameter or result, after Cranelift's AbiParam.
struct AbiParam {
  // A parameter's temporary has the class promoted_class(type). If a Signed or Unsigned type is narrower than the
  // class, the caller must sign- or zero-extend an argument to the class, and the callee a result, after LLVM's signext
  // and zeroext. If a Bits type is narrower, the bits above it are unspecified.
  DataType type;
  ArgumentPurpose purpose = ArgumentPurpose::Normal;
  // The aggregate passed by a StructArgument or returned by a function, otherwise null. With an aggregate, the data
  // type is the i type as wide as a pointer.
  TypeID aggregate;

  bool operator==(const AbiParam &) const = default;
};

// The type of a function, after Cranelift's Signature.
struct Signature {
  std::span<AbiParam> params;
  // The type has zero bits if the function returns no value.
  AbiParam result;
  bool variadic = false;
};

} // namespace pepp::tc::ssa
