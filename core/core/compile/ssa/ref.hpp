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

#include <bit>
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// The kind of entity a Ref designates. An Int ref stores its value in place of an index.
enum class RefKind : u8 {
  // A temporary of the function.
  Tmp,
  // A number or symbol address of the function.
  Con,
  // A small signed integer, such as the size operand of a blit.
  Int,
  // An aggregate type of the module.
  Type,
  // A stack-frame slot, created by register allocation for a spill.
  Slot,
  // A call site in the function.
  Call,
  // A base, index, scale and offset operand, created by instruction selection.
  Mem,
};

// The index of a function's temporary. Zero is null.
using TmpID = pepp::OpaqueHandle<struct TmpTag, u32>;
// The index of a function's constant.
using ConID = pepp::OpaqueHandle<struct ConTag, u32>;
// The index of a call site in a function.
using CallID = pepp::OpaqueHandle<struct CallTag, u32>;
// The index of an aggregate type in a module. Zero is null.
using TypeID = pepp::OpaqueHandle<struct TypeTag, u32>;

// An operand of an IL instruction. The default Ref is null.
struct Ref {
  RefKind kind = RefKind::Tmp;
  // Tmp index 0 is reserved for the null Ref.
  u32 index = 0;

  bool operator==(const Ref &) const = default;
  explicit constexpr operator bool() const noexcept { return *this != Ref{}; }

  static constexpr Ref tmp(TmpID id) noexcept { return Ref{RefKind::Tmp, id.value}; }
  static constexpr Ref con(ConID id) noexcept { return Ref{RefKind::Con, id.value}; }
  static constexpr Ref call(CallID id) noexcept { return Ref{RefKind::Call, id.value}; }
  static constexpr Ref integer(i32 value) noexcept { return Ref{RefKind::Int, std::bit_cast<u32>(value)}; }
  // Must only be called on a Tmp ref.
  constexpr TmpID tmp_id() const noexcept { return TmpID{index}; }
  // Must only be called on a Con ref.
  constexpr ConID con_id() const noexcept { return ConID{index}; }
  // Must only be called on a Call ref.
  constexpr CallID call_id() const noexcept { return CallID{index}; }
  // Must only be called on an Int ref.
  constexpr i32 int_value() const noexcept { return std::bit_cast<i32>(index); }
};

// Con index 0 is reserved for the value of an uninitialized temporary, and index 1 for zero.
inline constexpr Ref undef = Ref::con(ConID{0});
inline constexpr Ref zero_con = Ref::con(ConID{1});

} // namespace pepp::tc::ssa
