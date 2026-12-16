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
#include <bit>
#include <cmath>
#include <concepts>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include "core/compile/ssa/constant.hpp"
#include "core/compile/ssa/parser_detail.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::ssa::detail {

namespace {
// Converts a decimal literal in the classic locale. Returns nullopt for a value too large for T. Uses a stream, since
// floating-point std::from_chars needs macOS 26 and strtod follows the locale set by Qt. A stream applies strtof to a
// float ([facet.num.get.virtuals]p3), which rounds once.
template <std::floating_point T> std::optional<T> decimal_value(std::string_view text) {
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  T value{};
  in >> value;
  // libc++ also sets failbit on underflow. The value is then a subnormal or zero, which we accept.
  if (in.fail() && !(std::fabs(value) < std::numeric_limits<T>::min())) return std::nullopt;
  return value;
}

// Converts an infinity or NaN literal, inverting the printer's float_text(). Returns nullopt if the payload reaches the
// quiet bit.
template <std::floating_point T> std::optional<T> nonfinite_value(std::string_view text) {
  using Bits = FloatBits<T>;
  const bool negative = text.starts_with('-');
  if (negative) text.remove_prefix(1);
  Bits raw = std::bit_cast<Bits>(std::numeric_limits<T>::infinity());
  if (text.starts_with("NaN")) raw |= quiet_bit<T>;
  if (const auto colon = text.find(':'); colon != text.npos) {
    // Skip ":0x".
    const auto payload = bits::from_chars_exact<u64>(text.substr(colon + 3), 16);
    if (!payload || *payload >= quiet_bit<T>) return std::nullopt;
    raw |= static_cast<Bits>(*payload);
  }
  if (negative) raw |= Bits{1} << (8 * sizeof(T) - 1);
  return std::bit_cast<T>(raw);
}

// Returns the literal as a T. Rejects one out of range.
template <std::floating_point T> T float_value(const Token &tok) {
  const bool is_decimal = tok.text.find_first_of("IN") == std::string_view::npos;
  const auto value = is_decimal ? decimal_value<T>(tok.text) : nonfinite_value<T>(tok.text);
  if (!value) throw ParserError(UnaryError::Literal_OutOfRange, tok.text, tok.location);
  return *value;
}
} // namespace

Con literal_con(const Token &tok, std::optional<ValueClass> cls) {
  const bool is_float = tok.is_category(Category::Float);
  if (cls == ValueClass::F32) return Con{float_value<float>(tok)};
  else if (cls == ValueClass::F64 || (is_float && !cls)) return Con{float_value<double>(tok)};
  else if (is_float) throw ParserError(UnaryError::Constant_Class, tok.text, tok.location);
  return Con{static_cast<i64>(tok.value)};
}

} // namespace pepp::tc::ssa::detail
