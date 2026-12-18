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
#include "core/langs/c/lex/literal_float.hpp"
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <type_traits>
#include "core/langs/c/lex/literal_digits.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

namespace {

using enum FloatLiteralErrorKind;

// Returns the error for text that is not a floating constant.
std::unexpected<FloatLiteralError> invalid_digits() { return std::unexpected(FloatLiteralError{InvalidDigits}); }

// The text of a floating constant without prefix, separators, and suffix.
struct Parts {
  // The significand and exponent without separators (e.g., 1.5e-3).
  std::string digits;
  bool is_hex = false;
};

// Move the digits at the front of the text to the end of the output, dropping separators. Returns the number moved, or
// nullopt if a separator is misplaced.
std::optional<std::size_t> read_digits(std::string_view &text, bits::Radix radix, bool allow_separators,
                                       std::string &out) {
  const auto run = take_digit_run(text, radix, allow_separators);
  if (!run) return std::nullopt;
  const auto before = out.size();
  for (const char c : *run)
    if (c != '\'') out += c;
  return out.size() - before;
}

// The size of the significand of a floating constant.
struct Significand {
  std::size_t digit_count;
  bool has_point;
};

// Move the whole-number part, the point, and the fraction part to the end of the output. Returns their digit count and
// whether a point was present.
std::expected<Significand, FloatLiteralError> read_significand(std::string_view &text, bits::Radix radix,
                                                               bool allow_separators, std::string &out) {
  const auto whole = read_digits(text, radix, allow_separators, out);
  if (!whole) return invalid_digits();
  const bool has_point = text.starts_with('.');
  if (!has_point) return Significand{*whole, false};
  text.remove_prefix(1);
  out += '.';
  const auto fraction = read_digits(text, radix, allow_separators, out);
  if (!fraction) return invalid_digits();
  else return Significand{*whole + *fraction, true};
}

// Move an exponent (e.g., e-5 or p3) at the front of the text to the end of the output. Returns whether one was
// present, or an error if its digits are missing or misplaced.
std::expected<bool, FloatLiteralError> read_exponent(std::string_view &text, bool is_hex, bool allow_separators,
                                                     std::string &out) {
  const char letter = is_hex ? 'p' : 'e';
  if (text.empty() || (text.front() != letter && text.front() != letter - 'a' + 'A')) return false;
  out += text.front();
  text.remove_prefix(1);
  if (text.starts_with('+') || text.starts_with('-')) {
    out += text.front();
    text.remove_prefix(1);
  }
  const auto digits = read_digits(text, bits::Radix::Decimal, allow_separators, out);
  if (!digits || *digits == 0) return invalid_digits();
  else return true;
}

// Consume the prefix, significand, and exponent. Rejects a constant with no digits, a hexadecimal one with no exponent,
// or a decimal one with neither point nor exponent (C23 6.4.4.2p1, p3).
std::expected<Parts, FloatLiteralError> read_parts(std::string_view &text, bool allow_separators) {
  Parts parts;
  parts.is_hex = take_radix_prefix(text, 'x');
  const auto radix = parts.is_hex ? bits::Radix::Hexadecimal : bits::Radix::Decimal;
  const auto significand = read_significand(text, radix, allow_separators, parts.digits);
  if (!significand) return std::unexpected(significand.error());
  const auto has_exponent = read_exponent(text, parts.is_hex, allow_separators, parts.digits);
  if (!has_exponent) return std::unexpected(has_exponent.error());
  else if (significand->digit_count == 0) return invalid_digits();
  else if (!*has_exponent && (parts.is_hex || !significand->has_point)) return invalid_digits();
  else return parts;
}

// Returns the type selected by the suffix, or nullopt if the suffix is malformed.
std::optional<BuiltinKind> read_suffix(std::string_view text) noexcept {
  if (text.empty()) return BuiltinKind::Double;
  else if (text == "f" || text == "F") return BuiltinKind::Float;
  else if (text == "l" || text == "L") return BuiltinKind::LongDouble;
  else return std::nullopt;
}

// Returns the size and alignment of a floating type in the layout.
TypeSpec spec_of(BuiltinKind kind, const DataLayout &layout) noexcept {
  switch (kind) {
  case BuiltinKind::Float: return layout.float_t;
  case BuiltinKind::Double: return layout.double_t;
  case BuiltinKind::LongDouble: return layout.ldouble_t;
  default: PEPP_UNREACHABLE();
  }
}

#if PEPP_HAS_DOUBLE_FROM_CHARS
// Returns the exponent in the digits, or zero if there is none. Clamps an exponent too large for an int to a value
// beyond every format.
int exponent_of(std::string_view digits, bool is_hex) {
  const auto marker = digits.find_first_of(is_hex ? "pP" : "eE");
  if (marker == std::string_view::npos) return 0;
  auto text = digits.substr(marker + 1);
  const bool is_negative = text.starts_with('-');
  if (is_negative || text.starts_with('+')) text.remove_prefix(1);
  int exponent = 0;
  if (std::from_chars(text.data(), text.data() + text.size(), exponent).ec == std::errc::result_out_of_range)
    exponent = 1 << 20;
  return is_negative ? -exponent : exponent;
}

// Returns the place of the first nonzero digit of the significand, or nullopt if every digit is zero. Whole-number
// digits give their count from that digit, and a zero whole-number part gives minus the zeros after the point, so the
// significand lies in [base^(place-1), base^place).
std::optional<int> place_of(std::string_view significand) {
  const auto point = significand.find('.');
  const auto whole = significand.substr(0, point);
  const auto fraction = point == std::string_view::npos ? std::string_view() : significand.substr(point + 1);
  if (const auto first = whole.find_first_not_of('0'); first != std::string_view::npos)
    return static_cast<int>(whole.size() - first);
  else if (const auto lead = fraction.find_first_not_of('0'); lead != std::string_view::npos)
    return -static_cast<int>(lead);
  else return std::nullopt;
}

// Returns true if the digits denote a value of at least one. For an out-of-range conversion, that means overflow
// rather than underflow.
bool is_at_least_one(const Parts &parts) {
  const auto place = place_of(std::string_view(parts.digits).substr(0, parts.digits.find_first_of("eEpP")));
  if (!place) return false;
  // A hexadecimal digit scales the value by 4 bits.
  else return (parts.is_hex ? 4 * *place : *place) + exponent_of(parts.digits, parts.is_hex) > 0;
}
#endif

// Returns the Float value nearest to the digits (C23 6.4.4.2p4). An underflow rounds to zero, and an overflow returns
// OutOfRange (C23 6.4.4p2).
template <typename Float> std::expected<Float, FloatLiteralErrorKind> convert(const Parts &parts) {
  Float value{};
#if PEPP_HAS_DOUBLE_FROM_CHARS
  const auto *last = parts.digits.data() + parts.digits.size();
  const auto format = parts.is_hex ? std::chars_format::hex : std::chars_format::general;
  const auto [end, error] = std::from_chars(parts.digits.data(), last, value, format);
  if (error == std::errc::result_out_of_range) {
    if (is_at_least_one(parts)) return std::unexpected(OutOfRange);
    else return Float{0};
  } else if (error != std::errc() || end != last) return std::unexpected(InvalidDigits);
#else
  const std::string text = parts.is_hex ? "0x" + parts.digits : parts.digits;
  char *end = nullptr;
  errno = 0;
  if constexpr (std::is_same_v<Float, float>) value = std::strtof(text.c_str(), &end);
  else value = std::strtod(text.c_str(), &end);
  if (errno == ERANGE && std::isinf(value)) return std::unexpected(OutOfRange);
  else if (end != text.c_str() + text.size()) return std::unexpected(InvalidDigits);
#endif
  return value;
}

// Returns the digits rounded to binary32 for a four-byte type or binary64 for an eight-byte type, and UnsupportedFormat
// for any other size.
std::expected<double, FloatLiteralErrorKind> convert_bytes(u8 bytes, const Parts &parts) {
  if (bytes == sizeof(float)) return convert<float>(parts);
  else if (bytes == sizeof(double)) return convert<double>(parts);
  else return std::unexpected(UnsupportedFormat);
}

} // namespace

std::expected<FloatLiteral, FloatLiteralError> parse_float_literal(std::string_view text, const DataLayout &layout,
                                                                   const CompileOptions &options) {
  const auto size = text.size();
  const auto parts = read_parts(text, options.std >= CStd::C23);
  if (!parts) return std::unexpected(parts.error());
  const auto kind = read_suffix(text);
  // Leftover text starting with a letter or '_' is a bad suffix. Other leftover text (e.g., the .2 in 1.5.2) makes the
  // number malformed.
  if (!kind && (bits::is_ascii_alpha(text.front()) || text.front() == '_'))
    return std::unexpected(FloatLiteralError{InvalidSuffix, size - text.size()});
  else if (!kind) return invalid_digits();
  else if (const auto value = convert_bytes(spec_of(*kind, layout).size, *parts); !value)
    return std::unexpected(FloatLiteralError{value.error()});
  else return FloatLiteral{*value, *kind};
}

} // namespace pepp::tc::c
