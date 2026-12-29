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
#include <optional>
#include <span>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

enum class LayoutError : u8 {
  // Void, a function, or an incomplete array, structure, union or enumeration (C23 6.5.3.4p1).
  Unsized,
  // Larger than the maximum value of size_t, so sizeof cannot yield the size (C23 6.5.3.4p5).
  TooLarge,
  // A variable length array, or an array of variable length arrays.
  VariableSize,
};

// Returns the maximum value of the target's size_t.
u64 size_max(const DataLayout &layout) noexcept;

// Returns the size and alignment of an object type on the target, or why it has none. A bit-precise integer's alignment
// is its byte width rounded up to a power of two, capped at the target's maximum alignment. Its size is padded to a
// multiple of that alignment.
std::expected<ObjectLayout, LayoutError> object_layout(TypeRef type, const DataLayout &layout) noexcept;

// Returns the size of the pointee of a pointer type, or nullopt if the pointee has no size (e.g., void).
std::optional<u64> pointee_size(TypeRef pointer_type, const DataLayout &layout) noexcept;

// Returns the alignment required by objects of the type, or 0 if it has none. An array has its element's alignment,
// even if its size is unknown or variable.
u32 type_alignment(TypeRef type, const DataLayout &layout) noexcept;

// Returns a bit-field's distance in bits from the least significant bit of an integer, given its distance from the bit
// allocated first, or the reverse. Big-endian targets allocate from the most significant bit down.
u64 bit_position(u64 distance, u64 width, u64 integer_bits, const DataLayout &layout) noexcept;

// Returns the distance in bits from the start of a record to the first bit allocated to a bit-field member.
u64 data_bit_offset(const Member &member, const DataLayout &layout);

// Set each member's offset and each bit-field's bit position, and return the record's layout or why it has none. Every
// target places bit-fields by the RISC-V psABI's rules, and a big-endian one allocates from the most significant bit.
// An alignment specifier can raise a member's alignment above its type's. Callers must pass no bit-field wider than its
// type. Callers must pass an array of unknown size only as the last member of a structure (C23 6.7.2.1p3). A nonzero
// cap from #pragma pack lowers each member's alignment to the cap, including one from an alignment specifier. For a
// zero-width bit-field, the cap does not apply.
std::expected<ObjectLayout, LayoutError> record_layout(StructOrUnion kind, std::span<Member> members,
                                                       const DataLayout &layout, u8 maximum_field_alignment);

} // namespace pepp::tc::c
