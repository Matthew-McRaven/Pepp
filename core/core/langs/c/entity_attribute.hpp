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

#include <string_view>

namespace pepp::tc::c {

// A deprecated or nodiscard attribute of one entity.
struct EntityAttribute {
  // Without surrounding underscores (e.g., nodiscard, warn_unused_result). Empty if the entity lacks the attribute.
  std::string_view name;
  // The string literal of the attribute. Empty if there is none, or if it has a prefix other than u8.
  std::string_view message;

  explicit operator bool() const noexcept { return !name.empty(); }
};

// The attributes of one entity.
struct EntityAttributes {
  EntityAttribute deprecated;
  EntityAttribute nodiscard;
  // Set for __attribute__((noreturn)), not for [[noreturn]].
  bool is_noreturn = false;
  bool is_noinline = false;

  // Keep an attribute already set, since the first marked declaration marks the entity (C23 6.7.12.2p3, 6.7.12.4p5).
  void merge(const EntityAttributes &other) noexcept {
    if (!deprecated) deprecated = other.deprecated;
    if (!nodiscard) nodiscard = other.nodiscard;
    is_noreturn |= other.is_noreturn;
    is_noinline |= other.is_noinline;
  }
  // Prefer the attributes of the argument over those already set. Callers must pass attributes written earlier.
  void merge_earlier(const EntityAttributes &earlier) noexcept {
    auto merged = earlier;
    merged.merge(*this);
    *this = merged;
  }
};

} // namespace pepp::tc::c
