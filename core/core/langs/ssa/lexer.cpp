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
#include "core/langs/ssa/lexer.hpp"
#include <algorithm>
#include <optional>
#include "core/ds/unicode/scalar.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/langs/expr/lexer.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::ssa {

namespace {

// Returns true for an identifier character or a byte of a non-ASCII UTF-8 sequence.
bool is_suffix_char(char c) noexcept { return is_ident_char(c) || static_cast<u8>(c) >= 0x80; }

// Returns the number of leading characters that satisfy the predicate.
std::size_t length_while(std::string_view text, bool (*predicate)(char) noexcept) noexcept {
  return static_cast<std::size_t>(std::ranges::find_if_not(text, predicate) - text.begin());
}

// Returns the number of leading lowercase hexadecimal digits.
std::size_t lowercase_hex_length(std::string_view text) noexcept {
  return std::min(text.find_first_not_of("0123456789abcdef"), text.size());
}

struct Number {
  std::size_t length;
  // True for a number with a fraction or an exponent.
  bool is_float;
};

// Returns the length of the unsigned number starting the text and whether it is a float. Callers must pass text
// beginning with a digit.
Number read_number(std::string_view text) noexcept {
  const auto digits = [](std::string_view from) { return bits::digits_length(from, bits::Radix::Decimal); };
  Number ret{digits(text), false};
  if (const auto tail = text.substr(ret.length); tail.starts_with('.') && digits(tail.substr(1)))
    ret = {ret.length + 1 + digits(tail.substr(1)), true};
  if (const auto tail = text.substr(ret.length);
      (tail.starts_with("e+") || tail.starts_with("e-")) && digits(tail.substr(2)))
    ret = {ret.length + 2 + digits(tail.substr(2)), true};
  return ret;
}

// Returns the length of the unsigned infinity or NaN starting the text, or 0 if there is none.
std::size_t nonfinite_length(std::string_view text) noexcept {
  const auto word = text.substr(0, length_while(text, is_ident_char));
  if (word == "Inf") return word.size();
  else if (word != "NaN" && word != "sNaN") return 0;
  // A payload is nonzero and written without leading zeros.
  if (const auto tail = text.substr(word.size()); tail.starts_with(":0x") && !tail.starts_with(":0x0"))
    if (const auto payload = lowercase_hex_length(tail.substr(3))) return word.size() + 3 + payload;
  // A signaling NaN needs a payload.
  return word == "NaN" ? word.size() : 0;
}

struct Escape {
  u32 value;
  std::size_t length;
  // True for \u and \U, which encode a code point. Other escapes encode one byte.
  bool is_code_point;
};

// Returns the escape starting the text, or nullopt if it is malformed or not a Unicode scalar. Callers must pass text
// beginning with a backslash.
std::optional<Escape> read_escape(std::string_view text) noexcept {
  if (text.size() < 2) return std::nullopt;
  const char letter = text[1];
  if (std::string_view{"nrt\"\\"}.find(letter) != std::string_view::npos)
    return Escape{*bits::simple_escape_value(letter), 2, false};

  std::size_t count = 0;
  if (letter == 'x') count = 2;
  else if (letter == 'u') count = 4;
  else if (letter == 'U') count = 8;
  else return std::nullopt;
  const auto digits = text.substr(2, count);
  if (lowercase_hex_length(digits) != count) return std::nullopt;
  const auto value = static_cast<u32>(bits::saturating_u64(digits, 16));
  const bool is_code_point = letter != 'x';
  if (is_code_point && !bts::is_valid_scalar(value)) return std::nullopt;
  return Escape{value, 2 + count, is_code_point};
}

// Returns the length of the string element starting the text, or 0 if it is a control character or a malformed escape.
std::size_t element_length(std::string_view text) noexcept {
  if (text.front() == '\\') {
    const auto escape = read_escape(text);
    return escape ? escape->length : 0;
  }
  return static_cast<u8>(text.front()) < 0x20 || text.front() == 0x7f ? 0 : 1;
}

// Returns the length of the string-literal starting the text, quotes included, or 0 if it is malformed or unclosed.
// Callers must pass text beginning with a quote.
std::size_t string_length(std::string_view text) noexcept {
  std::size_t length = 1;
  while (length < text.size() && text[length] != '"') {
    const auto element = element_length(text.substr(length));
    if (!element) return 0;
    length += element;
  }
  return length < text.size() ? length + 1 : 0;
}

struct PunctText {
  std::string_view text;
  Punct kind;
};

// The first match wins, so each punctuator must precede its prefixes (e.g., -> before -).
constexpr PunctText puncts[] = {
    {"...", Punct::Dot3}, {"->", Punct::Arrow}, {"<{", Punct::LAngleBrace}, {"}>", Punct::RAngleBrace},
    {"{", Punct::LBrace}, {"}", Punct::RBrace}, {"(", Punct::LParen},       {")", Punct::RParen},
    {"[", Punct::LBrack}, {"]", Punct::RBrack}, {":", Punct::Colon},        {",", Punct::Comma},
    {"=", Punct::Eq},     {"+", Punct::Plus},   {"-", Punct::Minus},
};

struct KeywordText {
  std::string_view text;
  Keyword kind;
};

constexpr KeywordText keywords[] = {
    {"target", Keyword::Target},
    {"form", Keyword::Form},
    {"define", Keyword::Define},
    {"declare", Keyword::Declare},
    {"attributes", Keyword::Attributes},
    {"internal", Keyword::Internal},
    {"common", Keyword::Common},
    {"global", Keyword::Global},
    {"constant", Keyword::Constant},
    {"zeroinitializer", Keyword::Zeroinitializer},
    {"x", Keyword::X},
    {"c", Keyword::C},
    {"undef", Keyword::Undef},
};

} // namespace

bool is_ident_char(char c) noexcept { return expr::is_name_part(c, expr::Options::Identifiers::Dotted); }

std::string Token::string_value() const {
  std::string ret;
  for (std::size_t i = 0; i < text.size();) {
    if (text[i] != '\\') ret += text[i++];
    else {
      const auto escape = read_escape(text.substr(i)).value();
      if (escape.is_code_point) bts::append_utf8(ret, escape.value);
      else ret += static_cast<char>(escape.value);
      i += escape.length;
    }
  }
  return ret;
}

std::string_view to_string(Punct p) noexcept {
  for (const auto &punct : puncts)
    if (punct.kind == p) return punct.text;
  return {};
}

std::string_view to_string(Keyword k) noexcept {
  for (const auto &keyword : keywords)
    if (keyword.kind == k) return keyword.text;
  return {};
}

std::optional<Keyword> classify_keyword(std::string_view name) noexcept {
  for (const auto &keyword : keywords)
    if (keyword.text == name) return keyword.kind;
  return std::nullopt;
}

std::string token_repr(const Token &tok) {
  using lex::TokenCategory;
  switch (tok.category) {
  case TokenCategory::Eof: return "EoF()";
  case TokenCategory::Ident: return fmt::format("Identifier({})", tok.text);
  case TokenCategory::Int: return fmt::format("Integer({})", tok.text);
  case TokenCategory::String: return fmt::format("StringConstant({})", tok.text);
  case TokenCategory::Punct: return fmt::format("Literal({})", tok.text);
  case lex::category_of(Category::Keyword): return fmt::format("Keyword({})", tok.text);
  case lex::category_of(Category::ValueId): return fmt::format("ValueId({})", tok.text);
  case lex::category_of(Category::CaretId): return fmt::format("CaretId({})", tok.text);
  case lex::category_of(Category::SymbolRefId): return fmt::format("SymbolRefId({})", tok.text);
  case lex::category_of(Category::TypeAlias): return fmt::format("TypeAlias({})", tok.text);
  case lex::category_of(Category::Float): return fmt::format("Float({})", tok.text);
  default: return fmt::format("Invalid({})", tok.text);
  }
}

Token *Lexer::next_token() {
  const auto before = _cursor.location();
  skip_blanks();
  const bool has_space = _cursor.location() != before;
  auto *ret = token_arena().make<Token>(read_token());
  ret->set_flag(lex::TokenFlag::HasSpace, has_space);
  return ret;
}

void Lexer::skip_blanks() {
  for (skip_whitespace(); _cursor.rest().starts_with(';'); skip_whitespace())
    _cursor.advance(std::min(_cursor.rest().find('\n'), _cursor.rest().size()));
}

Token Lexer::take(lex::TokenCategory category, std::size_t length) {
  const auto start = _cursor.location();
  _cursor.advance(length);
  Token ret;
  static_cast<lex::TokenHeader &>(ret) = make_header(category, start, _cursor.select());
  return ret;
}

Token Lexer::take_punct(Punct kind, std::size_t length) {
  auto ret = take(lex::TokenCategory::Punct, length);
  ret.set_subcategory(kind);
  return ret;
}

Token Lexer::take_word(std::size_t length) {
  auto ret = take(lex::TokenCategory::Ident, length);
  if (const auto keyword = classify_keyword(ret.text)) {
    ret.category = lex::category_of(Category::Keyword);
    ret.set_subcategory(*keyword);
  }
  return ret;
}

Token Lexer::take_int(std::size_t length) {
  auto ret = take(lex::TokenCategory::Int, length);
  const std::optional<u64> value = ret.text.starts_with('-') ? std::optional<u64>(bits::from_chars_exact<i64>(ret.text))
                                                             : bits::from_chars_exact<u64>(ret.text);
  // A negative literal must fit i64, and any other must fit u64.
  if (!value) ret.category = lex::TokenCategory::Invalid;
  else ret.value = *value;
  return ret;
}

Token Lexer::take_string(std::size_t sigil_length) {
  const auto rest = _cursor.rest();
  const auto length = string_length(rest.substr(sigil_length));
  if (!length) return take(lex::TokenCategory::Invalid, std::min(rest.find('\n'), rest.size()));
  const auto category = sigil_length ? lex::category_of(Category::SymbolRefId) : lex::TokenCategory::String;
  auto ret = take(category, sigil_length + length);
  ret.text = ret.text.substr(sigil_length + 1, length - 2);
  return ret;
}

std::optional<Token> Lexer::take_name(Category category, bool (*predicate)(char) noexcept) {
  const auto length = length_while(_cursor.rest().substr(1), predicate);
  if (length == 0) return std::nullopt;
  auto ret = take(lex::category_of(category), 1 + length);
  ret.text.remove_prefix(1);
  return ret;
}

Token Lexer::read_token() {
  using lex::TokenCategory;
  const auto rest = _cursor.rest();
  if (rest.empty()) return take(TokenCategory::Eof, 0);

  const char first = rest.front();
  const std::size_t sign = first == '-' ? 1 : 0;
  const auto magnitude = rest.substr(sign);
  if (!magnitude.empty() && bits::is_ascii_digit(magnitude.front())) {
    const auto number = read_number(magnitude);
    if (number.is_float) return take(lex::category_of(Category::Float), sign + number.length);
    else return take_int(sign + number.length);
  } else if (const auto nonfinite = nonfinite_length(magnitude)) {
    return take(lex::category_of(Category::Float), sign + nonfinite);
  } else if (bits::is_ascii_alpha(first) || first == '_') {
    return take_word(length_while(rest, is_ident_char));
  } else if (const std::size_t sigil = rest.starts_with("@\"") ? 1 : 0; sigil || first == '"') {
    return take_string(sigil);
  } else if (first == '%') {
    if (const auto name = take_name(Category::ValueId, is_suffix_char)) return *name;
  } else if (first == '^') {
    if (const auto name = take_name(Category::CaretId, is_suffix_char)) return *name;
  } else if (first == '@') {
    if (const auto name = take_name(Category::SymbolRefId, is_ident_char)) return *name;
  } else if (first == '!') {
    if (const auto name = take_name(Category::TypeAlias, is_suffix_char)) return *name;
  } else {
    for (const auto &punct : puncts)
      if (rest.starts_with(punct.text)) return take_punct(punct.kind, punct.text.size());
  }
  // A character that starts no token takes its whole UTF-8 sequence.
  const auto decoded = bts::decode_utf8(rest);
  return take(TokenCategory::Invalid, decoded ? decoded->length : 1);
}

} // namespace pepp::tc::ssa
