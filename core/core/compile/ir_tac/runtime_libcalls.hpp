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

#include <optional>
#include <string>
#include <string_view>
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/value_class.hpp"

namespace pepp::tc::tac {

// The compiler-rt function of an operation. Its name is the prefix, a letter for the width, and "i3".
struct Libcall {
  Opcode opcode;
  std::string_view prefix;
  // A shift takes its count as an int, whatever the width of the value.
  bool is_shift = false;
};
// Returns the compiler-rt function for an opcode, or nullptr if there is none.
const Libcall *find_libcall(Opcode opcode);
// Returns the name of the compiler-rt function for the operation in an integer class (e.g., __mulhi3).
std::string libcall_name(const Libcall &libcall, ValueClass cls);

// An integer operation performed by a compiler-rt function.
struct LibcallOperation {
  Opcode opcode;
  ValueClass cls;
};
// Returns the operation replaced by a compiler-rt function (e.g., mul in i16 for __mulhi3), or nullopt for any other
// symbol.
std::optional<LibcallOperation> find_libcall_operation(std::string_view symbol);

} // namespace pepp::tc::tac
