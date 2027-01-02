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

#include "core/compile/ir_tac/runtime_libcalls.hpp"
#include <algorithm>
#include <array>

namespace pepp::tc::tac {
namespace {
constexpr std::array libcalls{
    Libcall{Opcode::Mul, "__mul"},        Libcall{Opcode::Div, "__div"},        Libcall{Opcode::Udiv, "__udiv"},
    Libcall{Opcode::Rem, "__mod"},        Libcall{Opcode::Urem, "__umod"},      Libcall{Opcode::Shl, "__ashl", true},
    Libcall{Opcode::Sar, "__ashr", true}, Libcall{Opcode::Shr, "__lshr", true},
};

// Returns the compiler-rt letter for the width of an integer class (h, s or d).
char width_letter(ValueClass cls) {
  switch (cls) {
  case ValueClass::I16: return 'h';
  case ValueClass::I32: return 's';
  default: return 'd';
  }
}
} // namespace

const Libcall *find_libcall(Opcode opcode) {
  const auto it = std::ranges::find(libcalls, opcode, &Libcall::opcode);
  return it == libcalls.end() ? nullptr : &*it;
}

std::string libcall_name(const Libcall &libcall, ValueClass cls) {
  return std::string(libcall.prefix) + width_letter(cls) + "i3";
}

std::optional<LibcallOperation> find_libcall_operation(std::string_view symbol) {
  for (const Libcall &libcall : libcalls)
    for (const ValueClass cls : {ValueClass::I16, ValueClass::I32, ValueClass::I64})
      if (libcall_name(libcall, cls) == symbol) return LibcallOperation{libcall.opcode, cls};
  return std::nullopt;
}

} // namespace pepp::tc::tac
