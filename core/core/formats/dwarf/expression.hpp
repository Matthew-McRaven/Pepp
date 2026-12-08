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
#include <cstddef>
#include <expected>
#include <string>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/enums_ops.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::bts {

// The location of an object computed by a DWARF expression (Section 2.6.1.1).
struct SimpleLocation {
  enum class Kind : u8 {
    empty,    // No location (Section 2.6.1.1.1).
    memory,   // An address in memory (Section 2.6.1.1.2).
    implicit, // A value computed by DW_OP_stack_value (Section 2.6.1.1.4).
  };
  Kind kind = Kind::empty;
  // The address for memory, the object's value for implicit, and 0 for empty.
  u64 value = 0;
};

namespace detail {
// Limits the operations run by one expression, since DW_OP_skip and DW_OP_bra can loop.
inline constexpr size_t max_expression_steps = 1 << 16;

// The stack of a DWARF expression. Every entry has the generic type (Section 2.5.1).
class ExpressionStack {
public:
  // address_size must be 1, 2, 4 or 8.
  explicit ExpressionStack(u8 address_size) noexcept;

  bool ok() const noexcept { return error == nullptr; }
  // Set by the first failure. Null until then.
  const char *error = nullptr;
  // Truncate value to the generic type and push it (Section 2.5.1.1).
  void push(u64 value);
  // If the stack is empty, record an error and return 0.
  u64 pop() noexcept;
  // Apply a stack (Section 2.5.1.3), arithmetic (Section 2.5.1.4) or relational (Section 2.5.1.5 item 1) operation, and
  // record an error for any other. operand is the index for DW_OP_pick and the addend for DW_OP_plus_uconst.
  void apply(Operations op, u64 operand);

private:
  void binary(Operations op);
  void fail(const char *why) noexcept;
  // Sign-extend value from the generic type.
  i64 signed_value(u64 value) const noexcept;
  std::vector<u64> _entries;
  u8 _address_size;
};
} // namespace detail

// Evaluate a location expression (Section 2.6.1.1) using an address_size-byte generic type. Fails on composite
// locations, those needing a running target (e.g., registers, memory, frames), or those referncing another unit.
template <ElfEndian E>
std::expected<SimpleLocation, std::string> evaluate_location(bits::span<const u8> expression, u8 address_size) {
  using enum Operations;
  if (expression.empty()) return SimpleLocation{};
  else if (address_size != 1 && address_size != 2 && address_size != 4 && address_size != 8)
    return std::unexpected("unsupported address_size");
  detail::ExpressionStack stack(address_size);
  ByteCursor c{expression};
  for (size_t steps = 0; c.remaining() > 0; ++steps) {
    if (steps == detail::max_expression_steps) return std::unexpected("expression does not terminate");
    const auto op = static_cast<Operations>(c.fixed<u8>());
    switch (op) {
    case DW_OP_addr: stack.push(detail::read_address<E>(c, address_size)); break;
    case DW_OP_const1u: stack.push(c.fixed<u8>()); break;
    case DW_OP_const1s: stack.push(static_cast<i8>(c.fixed<u8>())); break;
    case DW_OP_const2u: stack.push(static_cast<u16>(c.fixed<U16<E>>())); break;
    case DW_OP_const2s: stack.push(static_cast<i16>(static_cast<u16>(c.fixed<U16<E>>()))); break;
    case DW_OP_const4u: stack.push(static_cast<u32>(c.fixed<U32<E>>())); break;
    case DW_OP_const4s: stack.push(static_cast<i32>(static_cast<u32>(c.fixed<U32<E>>()))); break;
    case DW_OP_const8u: [[fallthrough]];
    case DW_OP_const8s: stack.push(static_cast<u64>(c.fixed<U64<E>>())); break;
    case DW_OP_constu: stack.push(c.uleb()); break;
    case DW_OP_consts: stack.push(static_cast<u64>(c.sleb())); break;
    case DW_OP_pick: stack.apply(op, c.fixed<u8>()); break;
    case DW_OP_plus_uconst: stack.apply(op, c.uleb()); break;
    case DW_OP_skip: [[fallthrough]];
    case DW_OP_bra: {
      const auto offset = static_cast<i16>(static_cast<u16>(c.fixed<U16<E>>()));
      if (!c.ok() || (op == DW_OP_bra && stack.pop() == 0)) break;
      // Count the offset from the byte after the operand (Section 2.5.1.5 items 2 and 3).
      const auto target = static_cast<i64>(c.offset) + offset;
      if (target < 0 || static_cast<size_t>(target) > expression.size())
        return std::unexpected("branch target lies outside the expression");
      c.offset = static_cast<size_t>(target);
      break;
    }
    case DW_OP_nop: break;
    case DW_OP_stack_value: {
      // Only DW_OP_piece may follow DW_OP_stack_value (Section 2.6.1.1.4), and pieces are unsupported.
      if (c.remaining() != 0) return std::unexpected("DW_OP_stack_value is not the last operation");
      const auto value = stack.pop();
      if (!stack.ok()) return std::unexpected(stack.error);
      return SimpleLocation{.kind = SimpleLocation::Kind::implicit, .value = value};
    }
    default:
      if (op >= DW_OP_lit0 && op <= DW_OP_lit31) stack.push(bits::to_underlying(op) - bits::to_underlying(DW_OP_lit0));
      else stack.apply(op, 0);
    }
    if (!c.ok()) return std::unexpected(c.error);
    else if (!stack.ok()) return std::unexpected(stack.error);
  }
  const auto address = stack.pop();
  if (!stack.ok()) return std::unexpected(stack.error);
  return SimpleLocation{.kind = SimpleLocation::Kind::memory, .value = address};
}

} // namespace pepp::bts
