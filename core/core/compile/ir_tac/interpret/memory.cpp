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

#include "core/compile/ir_tac/interpret/memory.hpp"
#include <algorithm>
#include <cstring>
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/geom/interval.hpp"

namespace pepp::tc::tac {
namespace {

constexpr u64 max_capacity = u64{16} << 20;

// Returns the number of bytes from first_address addressable by a pointer of the size, up to max_capacity.
u64 capacity_for(u8 pointer_bytes) {
  const u64 limit = pointer_bytes >= 4 ? max_capacity : std::min(max_capacity, u64{1} << (8 * pointer_bytes));
  return limit - Memory::first_address;
}

} // namespace

Memory::Memory(bits::Order order, u8 pointer_bytes) : _order(order), _capacity(capacity_for(pointer_bytes)) {}

std::expected<u64, RunErrorCode> Memory::allocate(u64 size, u64 alignment) {
  const u64 start = bits::align_up(first_address + _bytes.size(), alignment);
  const u64 offset = start - first_address;
  if (offset > _capacity || size > _capacity - offset) return std::unexpected(RunErrorCode::OutOfMemory);
  _bytes.resize(offset + size);
  return start;
}

void Memory::release(u64 mark) { _bytes.resize(mark); }

std::expected<std::span<u8>, RunErrorCode> Memory::bytes(u64 address, u64 size) {
  // An address below first_address wraps to a large offset.
  const u64 offset = address - first_address;
  if (offset > _bytes.size() || size > _bytes.size() - offset) return std::unexpected(RunErrorCode::OutOfBounds);
  return std::span{_bytes}.subspan(offset, size);
}

std::expected<u64, RunErrorCode> Memory::read(u64 address, u8 size) {
  return bytes(address, size).transform([this](std::span<u8> span) {
    return bits::memcpy_endian<u64>(std::span<const u8>{span}, _order);
  });
}

std::expected<void, RunErrorCode> Memory::write(u64 address, u8 size, u64 value) {
  return bytes(address, size).transform(
      [this, value](std::span<u8> span) { bits::memcpy_endian(span, _order, value); });
}

std::expected<void, RunErrorCode> Memory::copy(u64 source, u64 destination, u64 size) {
  const auto from = bytes(source, size);
  if (!from) return std::unexpected(from.error());
  const auto to = bytes(destination, size);
  if (!to) return std::unexpected(to.error());
  using Interval = pepp::core::Interval<u64>;
  // A zero size yields empty intervals, which intersect nothing.
  const Interval source_region{source, source + size - 1}, destination_region{destination, destination + size - 1};
  if (source == destination) return {};
  else if (pepp::core::intersects(source_region, destination_region))
    return std::unexpected(RunErrorCode::OverlappingCopy);
  std::memcpy(to->data(), from->data(), size);
  return {};
}

} // namespace pepp::tc::tac
