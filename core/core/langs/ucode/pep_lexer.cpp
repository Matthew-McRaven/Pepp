/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/ucode/pep_lexer.hpp"
#include <cctype>
#include <charconv>
#include <limits>
#include <optional>
#include <system_error>
#include <type_traits>
#include "core/ds/string_compare.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {
namespace {
// Length of the identifier at the start of rest, or 0 if there is none.
std::size_t identifier_length(std::string_view rest) noexcept {
  if (rest.empty() || !(bits::is_ascii_alpha(rest[0]) || rest[0] == '_')) return 0;
  std::size_t len = 1;
  while (len < rest.size() && bits::is_ascii_ident(rest[len])) ++len;
  return len;
}

// Index in rest just past the digits that begin at index start.
std::size_t digits_end(std::string_view rest, std::size_t start, bool (*digit)(char) noexcept) noexcept {
  std::size_t end = start;
  while (end < rest.size() && digit(rest[end])) ++end;
  return end;
}

// Parse digits into value, saturating if they overflow it.
void parse_digits(std::string_view digits, int base, u64 &value) noexcept {
  if (std::from_chars(digits.data(), digits.data() + digits.size(), value, base).ec == std::errc::result_out_of_range)
    value = std::numeric_limits<u64>::max();
}

std::optional<MicroPunct> punct_of(char c) noexcept {
  switch (c) {
  case '[': return MicroPunct::LBracket;
  case ']': return MicroPunct::RBracket;
  case '=': return MicroPunct::Eq;
  case ',': return MicroPunct::Comma;
  case ';': return MicroPunct::Semicolon;
  default: return std::nullopt;
  }
}
} // namespace

MicroLexer::MicroLexer(support::SeekableData &&data) : LexerBase(std::move(data)) {}

MicroToken MicroLexer::make_token(TokenCategory category, support::Location start,
                                  std::string_view text) const noexcept {
  MicroToken tok;
  static_cast<TokenHeader &>(tok) = make_header(category, start, text);
  return tok;
}

template <typename Kind>
MicroToken MicroLexer::make_token(Kind kind, support::Location start, std::string_view text) const noexcept {
  if constexpr (std::is_same_v<Kind, MicroPunct>) {
    MicroToken tok = make_token(TokenCategory::Punct, start, text);
    tok.set_subcategory(kind);
    return tok;
  } else {
    return make_token(category_of(kind), start, text);
  }
}

MicroToken MicroLexer::next_token() {
  while (input_remains() && _cursor.peek() != '\n' && std::isspace(static_cast<unsigned char>(_cursor.peek())))
    _cursor.skip(1);
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();
  const auto token = [&](auto kind, std::size_t len, std::size_t drop_back = 0) {
    _cursor.advance(len);
    const auto text = _cursor.select();
    return make_token(kind, start, text.substr(0, text.size() - drop_back));
  };
  // Scan an integer whose digits follow prefix characters (e.g., the 0x of hexadecimal).
  const auto integer = [&](std::size_t prefix, Radix radix) {
    const bool hex = radix == Radix::Hexadecimal;
    MicroToken ret =
        token(TokenCategory::Int, digits_end(rest, prefix, hex ? bits::is_ascii_xdigit : bits::is_ascii_digit));
    parse_digits(ret.text.substr(prefix), hex ? 16 : 10, ret.value);
    ret.set_subcategory(radix);
    return ret;
  };

  MicroToken ret;
  std::size_t len = 0;
  if (rest.empty()) ret = make_token(TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(TokenCategory::Newline, start, _cursor.select());
  } else if (const auto punct = punct_of(rest[0])) ret = token(*punct, 1);
  else if ((len = identifier_length(rest))) {
    // UnitPre: and UnitPost: look like symbol declarations.
    if (len < rest.size() && rest[len] == ':') {
      const auto name = rest.substr(0, len);
      using ci_sv = std::basic_string_view<char, bts::ci_char_traits>;
      const ci_sv ci_name{name.data(), name.size()};
      if (ci_name == ci_sv{"UnitPre"}) ret = token(MicroCategory::UnitPre, len + 1);
      else if (ci_name == ci_sv{"UnitPost"}) ret = token(MicroCategory::UnitPost, len + 1);
      else ret = token(MicroCategory::SymbolDeclaration, len + 1, 1);
    } else ret = token(TokenCategory::Ident, len);
  } else if (bits::is_ascii_digit(rest[0]) && (len = digits_end(rest, 0, bits::is_ascii_digit)) < rest.size() &&
             rest[len] == '.') {
    ret = token(MicroCategory::LineNumber, len + 1);
    parse_digits(ret.text.substr(0, len), 10, ret.value);
  } else if ((rest.starts_with("0x") || rest.starts_with("0X")) && digits_end(rest, 2, bits::is_ascii_xdigit) > 2)
    ret = integer(2, Radix::Hexadecimal);
  else if (bits::is_ascii_digit(rest[0])) ret = integer(0, Radix::Decimal);
  else if (rest.starts_with("//")) {
    const auto newline = rest.find('\n');
    ret = token(TokenCategory::Comment, newline == rest.npos ? rest.size() : newline);
  } else ret = token(TokenCategory::Invalid, 1);
  _cursor.skip(0);
  return ret;
}

} // namespace pepp::tc::lex
