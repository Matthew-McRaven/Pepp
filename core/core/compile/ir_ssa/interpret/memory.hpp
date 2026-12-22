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

#include <expected>
#include <span>
#include <vector>
#include "core/compile/ir_ssa/interpret/run_error_code.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/order.hpp"

namespace pepp::tc::ssa {

// The byte-addressed memory of an interpreted program. Allocations grow upward from first_address.
class Memory {
public:
  // Address 0 lies outside the memory, so loading through a null pointer fails.
  static constexpr u64 first_address = 16;

  // The capacity is the smaller of 16 MiB and the address range of a pointer of the size in bytes.
  Memory(bits::Order order, u8 pointer_bytes);

  // Returns the address of new zeroed bytes. The alignment must be a power of two.
  std::expected<u64, RunErrorCode> allocate(u64 size, u64 alignment);
  // Returns the number of bytes allocated. Pass it to release() to free every later allocation.
  u64 mark() const noexcept { return _bytes.size(); }
  void release(u64 mark);

  // Returns the bytes at the address. Fails if any lies below first_address or past the last allocation.
  std::expected<std::span<u8>, RunErrorCode> bytes(u64 address, u64 size);
  // Reads an integer of 1 to 8 bytes in the memory's byte order.
  std::expected<u64, RunErrorCode> read(u64 address, u8 size);
  // Writes the low bytes of the value in the memory's byte order.
  std::expected<void, RunErrorCode> write(u64 address, u8 size, u64 value);
  // Copies bytes between regions. Fails if they partly overlap.
  std::expected<void, RunErrorCode> copy(u64 source, u64 destination, u64 size);

private:
  bits::Order _order;
  // The most bytes allocated from first_address.
  u64 _capacity;
  // Index 0 holds the byte at first_address.
  std::vector<u8> _bytes;
};

} // namespace pepp::tc::ssa
