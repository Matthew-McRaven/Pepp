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
#include <concepts>
#include <limits>
#include <optional>
#include <type_traits>
#include <variant>
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// The unsigned integer as wide as a floating-point type.
template <std::floating_point T> using FloatBits = std::conditional_t<sizeof(T) == sizeof(u32), u32, u64>;
// The quiet bit of a NaN, which is the highest stored bit of the significand.
template <std::floating_point T>
inline constexpr FloatBits<T> quiet_bit = FloatBits<T>{1} << (std::numeric_limits<T>::digits - 2);

// The address of a symbol plus a byte offset.
struct SymbolAddress {
  bts::StringID symbol;
  i64 offset = 0;
  bool operator==(const SymbolAddress &) const = default;
};

// The value written as undef, also held by an uninitialized temporary.
struct Undefined {
  bool operator==(const Undefined &) const = default;
};

// A constant of a function or data definition. An integer takes its width from the instruction's class or the item's
// data type.
struct Con {
  std::variant<Undefined, i64, float, double, SymbolAddress> value;
};

// Returns the bits of a floating-point constant. Otherwise returns nullopt.
inline std::optional<u64> float_bits(const Con &con) {
  if (const auto *single = std::get_if<float>(&con.value)) return std::bit_cast<u32>(*single);
  else if (const auto *wide = std::get_if<double>(&con.value)) return std::bit_cast<u64>(*wide);
  return std::nullopt;
}

} // namespace pepp::tc::ssa
