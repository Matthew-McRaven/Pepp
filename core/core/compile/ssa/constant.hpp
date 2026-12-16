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

#include <variant>
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// The address of a symbol plus a byte offset.
struct SymbolAddress {
  bts::StringID symbol;
  i64 offset = 0;
  bool operator==(const SymbolAddress &) const = default;
};

// The value of an uninitialized temporary.
struct Undefined {
  bool operator==(const Undefined &) const = default;
};

// A constant of a function. An integer constant takes its width from the class of the instruction using it.
struct Con {
  std::variant<Undefined, i64, float, double, SymbolAddress> value;
};

} // namespace pepp::tc::ssa
