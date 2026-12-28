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
#include <string_view>
#include "core/integers.h"

namespace pepp::tc::c {

class BuiltinTypes;
struct FunctionType;
class TypeTable;

// The type of a result or parameter in a library function's prototype.
enum class PrototypeType : u8 { None, Void, Int, Size, Pointer, ConstPointer, String, ConstString };

// A C library function also callable through a "__builtin_" name.
struct BuiltinFunction {
  // The name without "__builtin_".
  std::string_view name;
  PrototypeType result;
  // None fills the unused trailing slots.
  std::array<PrototypeType, 3> parameters;
  bool is_noreturn = false;
};

// Returns the function for a built-in name (e.g., __builtin_abort), or null for any other name.
const BuiltinFunction *find_builtin_function(std::string_view name) noexcept;
const FunctionType *function_type_of(const BuiltinFunction &function, TypeTable &types, const BuiltinTypes &builtins);

} // namespace pepp::tc::c
