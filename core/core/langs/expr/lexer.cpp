/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/expr/lexer.hpp"
#include "core/compile/lex/literal_length.hpp"
#include "core/ds/unicode/identifier.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::expr {

bool is_name_part(char c, Options::Identifiers identifiers) noexcept {
  using enum Options::Identifiers;
  return bits::is_ascii_ident(c) || ((identifiers == Dotted || identifiers == Gas) && (c == '.' || c == '$'));
}

namespace {
using Identifiers = Options::Identifiers;
using Integers = Options::Integers;

// Returns the byte length of the UTF-8 character starting the text if the identifier set is Gas and the predicate
// accepts its code point, or 0.
std::size_t extended_length(std::string_view text, Identifiers identifiers,
                            bool (*is_allowed)(char32_t) noexcept) noexcept {
  if (identifiers != Identifiers::Gas) return 0;
  const auto decoded = bts::decode_utf8(text);
  return decoded && is_allowed(decoded->code_point) ? decoded->length : 0;
}

// Returns the length of the identifier starting the text, or 0 if there is none. A leading % marks a function name
// (e.g., %hi), and the caller decides whether % may start one.
std::size_t identifier_length(std::string_view text, Identifiers identifiers) noexcept {
  const std::size_t percent = text.starts_with('%') ? 1 : 0;
  const auto name = text.substr(percent);
  std::size_t len = 0;
  if ((identifiers == Identifiers::LeadingDot || identifiers == Identifiers::Gas) && name.starts_with('.')) {
    // A . not followed by a name is the location counter, which a % cannot precede.
    if (name_start_length(name.substr(1), identifiers) == 0) return percent ? 0 : 1;
    len = 1;
  }
  const std::size_t head = name_start_length(name.substr(len), identifiers);
  if (head == 0) return 0;
  len += head;
  while (const std::size_t part = name_part_length(name.substr(len), identifiers)) len += part;
  return percent + len;
}

// Returns the length of the number at the start of rest. rest must start with a digit.
std::size_t number_length(std::string_view rest, Integers integers) noexcept {
  std::size_t len = 1;
  switch (integers) {
  case Integers::C: return bits::c_integer_length(rest);
  case Integers::Ld:
    // Take every word character to account for suffixes and multipliers.
    while (len < rest.size() && (bits::is_ascii_ident(rest[len]) || rest[len] == '.' || rest[len] == '$')) ++len;
    break;
  }
  return len;
}

std::optional<bits::ParsedInteger> parse_integer(std::string_view word, Integers integers) {
  switch (integers) {
  case Integers::C: return bits::c_integer(word);
  case Integers::Ld: return bits::ld_integer(word);
  }
  return std::nullopt;
}

struct PunctText {
  std::string_view text;
  Punct kind;
};

// Two-character operators first, so that << is not lexed as < <. A comma separates function arguments and otherwise
// ends the expression. The lexer emits . only for the location counter, so it is not listed.
constexpr PunctText puncts[] = {
    {"<<", Punct::LAngle2}, {">>", Punct::RAngle2}, {"<=", Punct::LAngleEq}, {">=", Punct::RAngleEq},
    {"==", Punct::Eq2},     {"!=", Punct::BangEq},  {"&&", Punct::Amp2},     {"||", Punct::Pipe2},
    {"(", Punct::LParen},   {")", Punct::RParen},   {",", Punct::Comma},     {"~", Punct::BitNot},
    {"!", Punct::Bang},     {"<", Punct::LAngle},   {">", Punct::RAngle},    {"+", Punct::Plus},
    {"-", Punct::Minus},    {"*", Punct::Star},     {"/", Punct::Slash},     {"%", Punct::Percent},
    {"&", Punct::Amp},      {"|", Punct::Pipe},     {"^", Punct::Caret},
};

// Returns the punctuator at the start of rest, or nullptr if there is none.
const PunctText *match_punct(std::string_view rest) noexcept {
  for (const auto &punct : puncts)
    if (rest.starts_with(punct.text)) return &punct;
  return nullptr;
}
} // namespace

std::size_t name_start_length(std::string_view text, Options::Identifiers identifiers) noexcept {
  using enum Options::Identifiers;
  if (text.empty()) return 0;
  const char c = text.front();
  if (static_cast<u8>(c) > 0x7F) return extended_length(text, identifiers, bts::is_extended_ident_start);
  const bool dot = c == '.' && identifiers == Dotted;
  const bool dollar = c == '$' && (identifiers == Dotted || identifiers == Gas);
  return bits::is_ascii_alpha(c) || c == '_' || dot || dollar ? 1 : 0;
}

std::size_t name_part_length(std::string_view text, Options::Identifiers identifiers) noexcept {
  if (text.empty()) return 0;
  else if (static_cast<u8>(text.front()) > 0x7F)
    return extended_length(text, identifiers, bts::is_extended_ident_continue);
  else return is_name_part(text.front(), identifiers) ? 1 : 0;
}

std::optional<UnaryOp> unary_op(Punct p) noexcept {
  switch (p) {
  case Punct::Plus: return UnaryOp::Plus;
  case Punct::Minus: return UnaryOp::Minus;
  case Punct::BitNot: return UnaryOp::BitNot;
  case Punct::Bang: return UnaryOp::LogicalNot;
  default: return std::nullopt;
  }
}

std::optional<BinaryOp> binary_op(Punct p) noexcept {
  switch (p) {
  case Punct::Star: return BinaryOp::Multiply;
  case Punct::Slash: return BinaryOp::Divide;
  case Punct::Percent: return BinaryOp::Modulo;
  case Punct::Plus: return BinaryOp::Add;
  case Punct::Minus: return BinaryOp::Subtract;
  case Punct::LAngle2: return BinaryOp::ShiftLeft;
  case Punct::RAngle2: return BinaryOp::ShiftRight;
  case Punct::LAngle: return BinaryOp::Less;
  case Punct::LAngleEq: return BinaryOp::LessEqual;
  case Punct::RAngle: return BinaryOp::Greater;
  case Punct::RAngleEq: return BinaryOp::GreaterEqual;
  case Punct::Eq2: return BinaryOp::Equal;
  case Punct::BangEq: return BinaryOp::NotEqual;
  case Punct::Amp: return BinaryOp::BitAnd;
  case Punct::Caret: return BinaryOp::BitXor;
  case Punct::Pipe: return BinaryOp::BitOr;
  case Punct::Amp2: return BinaryOp::LogicalAnd;
  case Punct::Pipe2: return BinaryOp::LogicalOr;
  default: return std::nullopt;
  }
}

std::string token_repr(const Token &tok) {
  using lex::TokenCategory;
  switch (tok.category) {
  case TokenCategory::Eof: return "EoF()";
  case TokenCategory::Newline: return "Newline()";
  case TokenCategory::Ident: return fmt::format("Identifier({})", tok.text);
  case TokenCategory::Punct: return fmt::format("Literal({})", tok.text);
  case TokenCategory::Char: return fmt::format("CharacterConstant({})", tok.text);
  case TokenCategory::Int:
    if (tok.radix() == bits::Radix::Hexadecimal) return fmt::format("Integer(0x{:X})", tok.value);
    return fmt::format("Integer({})", tok.value);
  default: return fmt::format("Invalid({})", tok.text);
  }
}

ExpressionLexer::ExpressionLexer(support::SeekableData &&data, Options options)
    : LexerWithArena(std::move(data)), _options(options) {}

void ExpressionLexer::skip_blanks() {
  while (input_remains()) {
    const auto next = _cursor.peek();
    if (next == ' ' || next == '\t' || next == '\r') _cursor.skip(1);
    else if (_options.newline_whitespace && next == '\n') _cursor.skip(1), _cursor.newline();
    else if (const auto rest = _cursor.rest();
             _options.block_comments && rest.starts_with("/*") && rest.find("*/", 2) != rest.npos) {
      scan_block_comment();
      _cursor.skip(0);
    } else break;
  }
}

Token *ExpressionLexer::next_token() { return token_arena().make<Token>(read_token()); }

Token ExpressionLexer::read_token() {
  using lex::TokenCategory;
  skip_blanks();
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();

  Token ret;
  std::size_t len = 0;
  if (rest.empty()) ret = make_token(TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(TokenCategory::Newline, start, _cursor.select());
  } else if (_options.block_comments && rest.starts_with("/*")) {
    // skip_blanks consumed any closed comment, so this one is unclosed.
    _cursor.advance(rest.size());
    ret = make_token(TokenCategory::Invalid, start, _cursor.select());
  } else if (bits::is_ascii_digit(rest[0])) {
    _cursor.advance(number_length(rest, _options.integers));
    ret = integer(start);
  } else if (_options.character_constants && (len = lex::char_constant_length(rest))) {
    _cursor.advance(len);
    // Omit open and close quotes.
    ret = make_token(TokenCategory::Char, start, _cursor.select().substr(1, len - 2));
  } else if ((_options.percent_identifiers || rest[0] != '%') &&
             (len = identifier_length(rest, _options.identifiers))) {
    _cursor.advance(len);
    // ld also has numbers that start with a letter or $, such as ax and $1F.
    if (_options.integers == Integers::Ld) ret = integer(start);
    if (ret.category != TokenCategory::Int) ret = name(start);
  } else if (const auto *punct = match_punct(rest)) {
    _cursor.advance(punct->text.size());
    ret = make_punct(punct->kind, start);
  } else {
    _cursor.advance(1);
    ret = make_token(TokenCategory::Invalid, start, _cursor.select());
  }
  _cursor.skip(0);
  return ret;
}

Token ExpressionLexer::make_token(lex::TokenCategory category, support::Location start,
                                  std::string_view text) const noexcept {
  Token tok;
  static_cast<lex::TokenHeader &>(tok) = make_header(category, start, text);
  return tok;
}

Token ExpressionLexer::integer(support::Location start) const noexcept {
  const auto text = _cursor.select();
  const auto parsed = parse_integer(text, _options.integers);
  if (!parsed) return make_token(lex::TokenCategory::Invalid, start, text);
  Token tok = make_token(lex::TokenCategory::Int, start, text);
  tok.value = parsed->value;
  tok.set_subcategory(parsed->radix);
  return tok;
}

Token ExpressionLexer::name(support::Location start) const noexcept {
  const auto text = _cursor.select();
  // The lexer only produces . where it is the location counter.
  if (text == ".") return make_punct(Punct::Dot, start);
  return make_token(lex::TokenCategory::Ident, start, text);
}

Token ExpressionLexer::make_punct(Punct kind, support::Location start) const noexcept {
  Token tok = make_token(lex::TokenCategory::Punct, start, _cursor.select());
  tok.set_subcategory(kind);
  return tok;
}

} // namespace pepp::tc::expr
