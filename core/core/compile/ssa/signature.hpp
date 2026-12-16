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
#include "core/compile/ssa/data_type.hpp"

namespace pepp::tc::ssa {

// The type of one parameter or result, after Cranelift's AbiParam.
struct AbiParam {
  // A parameter's temporary has the class promoted_class(type). If the type is narrower than the class, the bits
  // above it are unspecified.
  DataType type;
};

// The type of a function, after Cranelift's Signature.
struct Signature {
  std::span<AbiParam> params;
  // The type has zero bits if the function returns no value.
  AbiParam result;
  bool variadic = false;
};

} // namespace pepp::tc::ssa
