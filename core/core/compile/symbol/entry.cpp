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

#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/mask.hpp"

pepp::core::symbol::Entry::Entry(std::string_view name) noexcept : name(name) {}

bool pepp::core::symbol::Entry::is_singly_defined() const noexcept { return state == DefinitionState::Single; }

bool pepp::core::symbol::Entry::is_undefined() const noexcept { return state == DefinitionState::Undefined; }

bool pepp::core::symbol::Entry::is_constant() const noexcept {
  return std::holds_alternative<Constant>(aliased_symbol(*this).value);
}

const pepp::core::symbol::Entry &pepp::core::symbol::aliased_symbol(const Entry &entry) noexcept {
  const auto *ret = &entry;
  while (const auto *alias = std::get_if<Alias>(&ret->value)) ret = alias->target;
  return *ret;
}

const pepp::core::symbol::Location *pepp::core::symbol::location_of(const Entry &entry) noexcept {
  return std::get_if<Location>(&aliased_symbol(entry).value);
}

u64 pepp::core::symbol::numeric_value(const Entry &entry) noexcept {
  const auto *symbol = &entry;
  u64 addend = 0;
  while (const auto *alias = std::get_if<Alias>(&symbol->value)) {
    addend += static_cast<u64>(alias->addend);
    symbol = alias->target;
  }
  if (const auto *constant = std::get_if<Constant>(&symbol->value))
    return (constant->value + addend) & bits::mask(constant->bytes);
  else if (const auto *location = std::get_if<Location>(&symbol->value))
    return static_cast<u32>(location->address + addend);
  return 0;
}
