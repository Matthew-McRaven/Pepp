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
#include <span>
#include <stdexcept>
#include "core/compile/ir_tac/operation.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/copy.hpp"

namespace pepp::tc::tac {

// The index of a function's source location. Zero means no location.
using SourceLocationID = bts::OpaqueHandle<struct SourceLocationTag, u32>;

// A three-address instruction.
struct Ins {
  Operation op;
  // The class of the result. None without a result, except in Terminator::comparison_ins().
  ValueClass cls;
  // A 24-bit SourceLocationID, in padding before the result. Use location() and set_location().
  std::array<u8, 3> location_bytes{};
  // Null without a result.
  Ref to;
  std::array<Ref, 2> args;

  // Lets callers write {op, cls, to, args}, since the location bytes precede the result.
  constexpr Ins(Operation op, ValueClass cls, Ref to = {}, std::array<Ref, 2> args = {}) noexcept
      : op(op), cls(cls), to(to), args(args) {}

  SourceLocationID location() const noexcept {
    const std::span<const u8> bytes{location_bytes};
    return SourceLocationID{bits::memcpy_endian<u32>(bytes, bits::Order::LittleEndian)};
  }
  void set_location(SourceLocationID id) {
    if (id.value >= (1u << 24)) throw std::logic_error("Ins: the source location index exceeds 24 bits");
    bits::memcpy_endian(std::span<u8>{location_bytes}, bits::Order::LittleEndian, id.value);
  }
};

// Returns the number of bytes accessed by a Load or Store.
inline u32 load_store_size(const Ins &ins) {
  // A load without a data type reads as many bytes as its result class holds.
  const u32 width = ins.op.type().bits;
  return width ? width / 8 : size_of(ins.cls);
}

// Overwrite an instruction with nop to remove it, since erasing would shift every later ProgramPoint of the block.
inline constexpr Ins nop{Opcode::Nop, ValueClass::None};

} // namespace pepp::tc::tac
