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

#include "core/text/numbers.hpp"
#include <cmath>
#include <locale>
#include <sstream>
#include <string>

template <std::floating_point T> std::expected<T, std::errc> bits::from_chars_exact(std::string_view text) {
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  T value{};
  in >> std::noskipws >> value;
  if (text.empty() || !in.eof()) return std::unexpected(std::errc::invalid_argument);
  // libc++ stores infinity on overflow and libstdc++ stores the maximum, so compare the magnitude. libc++ also sets
  // failbit on underflow, which is a valid result.
  else if (in.fail() && std::fabs(value) >= std::numeric_limits<T>::max())
    return std::unexpected(std::errc::result_out_of_range);
  return value;
}

template std::expected<float, std::errc> bits::from_chars_exact<float>(std::string_view text);
template std::expected<double, std::errc> bits::from_chars_exact<double>(std::string_view text);

std::optional<bits::ParsedInteger> bits::c_integer(std::string_view word) {
  const bool hex = word.starts_with("0x") || word.starts_with("0X");
  const auto radix = hex ? bits::Radix::Hexadecimal : bits::Radix::Decimal;
  if (const auto value = from_chars_exact<u64>(hex ? word.substr(2) : word, bits::base_of(radix)))
    return ParsedInteger{*value, radix};
  return std::nullopt;
}

namespace {
char lower(char c) { return static_cast<char>(c | 0x20); }

// LD supports the following integer literal suffixes.
std::optional<bits::Radix> suffix_radix(char c) {
  switch (lower(c)) {
  case 'h': [[fallthrough]];
  case 'x': return bits::Radix::Hexadecimal;
  case 'b': return bits::Radix::Binary;
  case 'o': return bits::Radix::Octal;
  case 'd': return bits::Radix::Decimal;
  default: return std::nullopt;
  }
}

// The following suffixes multiply the integer by 1<<result
std::optional<int> multiplier_shift(std::string_view rest) {
  if (rest.empty()) return 0;
  else if (rest.size() != 1) return std::nullopt;
  switch (lower(rest[0])) {
  case 'k': return 10;
  case 'm': return 20;
  default: return std::nullopt;
  }
}

// $1F, 0x1F, 17, 017 (octal), each optionally followed by K or M.
std::optional<bits::ParsedInteger> ld_prefixed(std::string_view word) {
  auto radix = bits::Radix::Decimal;
  if (word.starts_with('$')) {
    radix = bits::Radix::Hexadecimal;
    word.remove_prefix(1);
  } else if (word.starts_with("0x") || word.starts_with("0X")) {
    radix = bits::Radix::Hexadecimal;
    word.remove_prefix(2);
  } else if (word.size() > 1 && word[0] == '0') radix = bits::Radix::Octal;
  u64 value = 0;
  const char *const end = word.data() + word.size();
  // Parse the integer minus the $/0x prefix, accounting for the multiplier suffix if present
  const auto [last, ec] = std::from_chars(word.data(), end, value, bits::base_of(radix));
  const auto shift = ec == std::errc{} ? multiplier_shift(std::string_view(last, end)) : std::nullopt;
  if (!shift || value > (~u64{0} >> *shift)) return std::nullopt;
  return bits::ParsedInteger{value << *shift, radix};
}

// 1Fh, 1Fx, 101b, 17o, 25d. Suffixes b/o/d need a leading digit, since `bad` is a name.
std::optional<bits::ParsedInteger> ld_suffixed(std::string_view word) {
  const auto radix = word.size() < 2 ? std::nullopt : suffix_radix(word.back());
  if (!radix || (*radix != bits::Radix::Hexadecimal && (word[0] < '0' || word[0] > '9'))) return std::nullopt;
  const auto value = bits::from_chars_exact<u64>(word.substr(0, word.size() - 1), bits::base_of(*radix));
  if (!value) return std::nullopt;
  return bits::ParsedInteger{*value, *radix};
}
} // namespace

std::optional<bits::ParsedInteger> bits::ld_integer(std::string_view word) {
  if (const auto prefixed = ld_prefixed(word)) return prefixed;
  return ld_suffixed(word);
}
