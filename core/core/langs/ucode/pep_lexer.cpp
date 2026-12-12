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

MicroToken MicroLexer::read_integer(support::Location start, std::string_view rest) noexcept {
  // A bare 0x is a decimal zero followed by an identifier.
  const bool is_hex = (rest.starts_with("0x") || rest.starts_with("0X")) && rest.size() > 2 &&
                      bits::is_ascii_xdigit(rest[2]);
  const auto radix = is_hex ? bits::Radix::Hexadecimal : bits::Radix::Decimal;
  const std::size_t prefix = is_hex ? 2 : 0;
  const auto len = prefix + bits::digits_length(rest.substr(prefix), radix);
  const bool is_line_number = !is_hex && rest.substr(len).starts_with('.');
  _cursor.advance(len + is_line_number);
  const auto text = _cursor.select();
  auto tok = make_token(is_line_number ? category_of(MicroCategory::LineNumber) : TokenCategory::Int, start, text);
  const auto digits = is_line_number ? text.substr(0, len) : text.substr(prefix);
  tok.value = bits::saturating_u64(digits, bits::base_of(radix));
  if (!is_line_number) tok.set_subcategory(radix);
  return tok;
}

MicroToken *MicroLexer::next_token() { return _arena.make<MicroToken>(read_token()); }

void MicroLexer::release_tokens() noexcept { _arena.reset(); }

MicroToken MicroLexer::read_token() {
  while (input_remains() && _cursor.peek() != '\n' && std::isspace(static_cast<unsigned char>(_cursor.peek())))
    _cursor.skip(1);
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();
  MicroToken ret;
  if (rest.empty()) ret = make_token(TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(TokenCategory::Newline, start, _cursor.select());
  } else if (const auto punct = punct_of(rest[0])) {
    _cursor.advance(1);
    ret = make_token(*punct, start, _cursor.select());
  } else if (const auto len = identifier_length(rest)) {
    // UnitPre: and UnitPost: look like symbol declarations.
    const bool has_colon = len < rest.size() && rest[len] == ':';
    _cursor.advance(len + has_colon);
    const auto text = _cursor.select();
    if (has_colon) {
      const auto name = rest.substr(0, len);
      using ci_sv = std::basic_string_view<char, bts::ci_char_traits>;
      const ci_sv ci_name{name.data(), name.size()};
      if (ci_name == ci_sv{"UnitPre"}) ret = make_token(MicroCategory::UnitPre, start, text);
      else if (ci_name == ci_sv{"UnitPost"}) ret = make_token(MicroCategory::UnitPost, start, text);
      else ret = make_token(MicroCategory::SymbolDeclaration, start, text.substr(0, text.size() - 1));
    } else ret = make_token(TokenCategory::Ident, start, text);
  } else if (bits::is_ascii_digit(rest[0])) ret = read_integer(start, rest);
  else if (rest.starts_with("//")) {
    const auto newline = rest.find('\n');
    _cursor.advance(newline == rest.npos ? rest.size() : newline);
    ret = make_token(TokenCategory::Comment, start, _cursor.select());
  } else {
    _cursor.advance(1);
    ret = make_token(TokenCategory::Invalid, start, _cursor.select());
  }
  _cursor.skip(0);
  return ret;
}

} // namespace pepp::tc::lex
