/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include <string_view>
#include <type_traits>
#include <variant>
#include "core/compile/symbol/types.hpp"

namespace pepp::core::symbol {
class Entry;

// A number, truncated to its width when read.
struct Constant {
  u64 value;
  u8 bytes;
  bool is_signed = false;
};

// The position of a label or location counter.
struct Location {
  // Counts sections from 0 in program order, unlike an ELF section header index.
  u16 section;
  // An offset into the section.
  u32 address;
  // The bytes occupied by the labeled line.
  u32 size = 0;
  // True if the labeled line is an instruction.
  bool is_code = false;
};

// The size and alignment of a common symbol, in bytes.
struct Common {
  u32 size, alignment;
};

// The value of another symbol in the same table plus a constant.
struct Alias {
  const Entry *target;
  i64 addend;
};

// A symbol, independent of any object file format.
class Entry {
public:
  explicit Entry(std::string_view name) noexcept;

  // Must outlive the entry.
  std::string_view name;
  DefinitionState state = DefinitionState::Undefined;
  Binding binding = Binding::Local;
  Visibility visibility = Visibility::Default;
  // Set by .type.
  std::optional<Type> declared_type;
  // In bytes, set by .size.
  std::optional<u64> declared_size;
  // Empty for an undefined symbol, and for a label until assign_addresses() places it.
  std::variant<std::monostate, Constant, Location, Common, Alias> value;

  bool is_singly_defined() const noexcept;
  bool is_undefined() const noexcept;
  // Returns true for a constant or an alias of one.
  bool is_constant() const noexcept;
};
// ObjectArena keeps a finalizer for each object that is not trivially destructible.
static_assert(std::is_trivially_destructible_v<Entry>);

// Returns the symbol ending a chain of aliases.
const Entry &aliased_symbol(const Entry &entry) noexcept;
// Returns the location of a label, ignoring the addends of aliases, or nullptr for any other symbol.
const Location *location_of(const Entry &entry) noexcept;
// Returns a constant or the address of a label, plus the addends of aliases, or 0 for any other symbol.
u64 numeric_value(const Entry &entry) noexcept;
} // namespace pepp::core::symbol
