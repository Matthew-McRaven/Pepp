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
#include "core/langs/asmb/asmb_lexer.hpp"
#include <cctype>
#include <charconv>
#include "core/compile/lex/literal_length.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {
namespace {
// Length of the directive at the start of rest, whose . must be followed by a letter, or 0 if there is none.
std::size_t directive_length(std::string_view rest) noexcept {
  if (rest.size() < 2 || rest[0] != '.' || !bits::is_ascii_alpha(rest[1])) return 0;
  std::size_t len = 2;
  while (len < rest.size() && bits::is_ascii_ident(rest[len])) ++len;
  return len;
}

// Length of the symbol declaration at the start of rest, including its trailing :, or 0 if there is none. If local,
// also match a local label, which starts with .L.
std::size_t symbol_length(std::string_view rest, bool local) noexcept {
  std::size_t len = 0;
  if (local && rest.starts_with(".L")) len = 2;
  else if (!rest.empty() && (bits::is_ascii_alpha(rest[0]) || rest[0] == '_')) len = 1;
  else return 0;
  while (len < rest.size() && bits::is_ascii_ident(rest[len])) ++len;
  return len < rest.size() && rest[len] == ':' ? len + 1 : 0;
}

// Length of the macro argument at the start of rest, including its leading \, or 0 if there is none. \() is the empty
// argument.
std::size_t macro_argument_length(std::string_view rest) noexcept {
  if (rest.size() < 2 || rest[0] != '\\') return 0;
  if (rest.starts_with("\\()")) return 3;
  const char head = rest[1];
  if (!(bits::is_ascii_alpha(head) || head == '_' || head == '@' || head == '+')) return 0;
  std::size_t len = 2;
  while (len < rest.size() && (bits::is_ascii_ident(rest[len]) || rest[len] == '.')) ++len;
  return len;
}

// Length of the unsigned decimal integer at the start of rest, or of the 0x-prefixed hexadecimal integer if radix is
// Hexadecimal.
std::size_t integer_length(std::string_view rest, Radix radix) noexcept {
  std::size_t len = radix == Radix::Hexadecimal ? 2 : 0;
  const auto digit = radix == Radix::Hexadecimal ? bits::is_ascii_xdigit : bits::is_ascii_digit;
  while (len < rest.size() && digit(rest[len])) ++len;
  return len;
}
} // namespace

AsmbLexer::AsmbLexer(support::SeekableData &&data, AsmbOptions options)
    : LexerBase(std::move(data)), _opts(std::move(options)) {}

std::string_view AsmbLexer::view(support::LocationInterval loc) const {
  const auto start_row = loc.lower().row, end_row = loc.upper().row;
  const auto maybe_start = _row_to_streampos.find(start_row), maybe_end = _row_to_streampos.find(end_row);
  if (maybe_start == _row_to_streampos.end() || maybe_end == _row_to_streampos.end()) return std::string_view{};
  const auto start_pos = maybe_start->second + loc.lower().column, end_pos = maybe_end->second + loc.upper().column;
  return _cursor.view_between(start_pos, end_pos);
}

AsmbToken AsmbLexer::make_token(TokenCategory category, support::Location start, std::string_view text) const noexcept {
  AsmbToken tok;
  static_cast<TokenHeader &>(tok) = make_header(category, start, text);
  return tok;
}

template <typename Kind>
AsmbToken AsmbLexer::make_token(Kind kind, support::Location start, std::string_view text) const noexcept {
  if constexpr (std::is_same_v<Kind, AsmbPunct>) {
    AsmbToken tok = make_token(TokenCategory::Punct, start, text);
    tok.set_subcategory(kind);
    return tok;
  } else {
    return make_token(category_of(kind), start, text);
  }
}

AsmbToken AsmbLexer::resume_after(support::SeekableData after, support::Location start) {
  resume_at(std::move(after));
  return make_token(AsmbCategory::Expression, start, view(since(start)));
}

std::size_t AsmbLexer::identifier_length(std::string_view rest) const noexcept {
  const auto head = [&](char c) {
    return bits::is_ascii_alpha(c) || c == '_' || (_opts.allow_at_in_ident && c == '@');
  };
  const auto tail = [&](char c) { return bits::is_ascii_ident(c) || (_opts.allow_dot_in_ident && c == '.'); };
  if (rest.empty() || !head(rest[0])) return 0;
  std::size_t len = 1;
  while (len < rest.size() && tail(rest[len])) ++len;
  return len;
}

AsmbToken AsmbLexer::next_token() {
  auto start = _cursor.location();
  // Ensure when a token starts a newline that we update row:location mapping.
  if (start.column == 0 && !_row_to_streampos.contains(start.row)) _row_to_streampos[start.row] = _cursor.end();

  while (input_remains() && _cursor.peek() != '\n' && std::isspace(static_cast<unsigned char>(_cursor.peek())))
    _cursor.skip(1);
  start = _cursor.location();
  const auto rest = _cursor.rest();
  const auto token = [&](auto kind, std::size_t len, std::size_t drop_front = 0, std::size_t drop_back = 0) {
    _cursor.advance(len);
    const auto text = _cursor.select();
    return make_token(kind, start, text.substr(drop_front, text.size() - drop_front - drop_back));
  };

  AsmbToken ret;
  std::size_t len = 0;
  if (rest.empty()) ret = make_token(TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(TokenCategory::Newline, start, _cursor.select());
  } else if (rest[0] == ',') ret = token(AsmbPunct::Comma, 1);
  else if (_opts.allow_parens && rest[0] == '(') ret = token(AsmbPunct::LParen, 1);
  else if (_opts.allow_parens && rest[0] == ')') ret = token(AsmbPunct::RParen, 1);
  else if ((len = macro_argument_length(rest)))
    ret = _opts.allow_macro_arguments ? token(AsmbCategory::MacroArgument, len, 1) : token(TokenCategory::Invalid, len);
  else if ((len = symbol_length(rest, _opts.allow_local_labels)))
    ret = token(AsmbCategory::SymbolDeclaration, len, 0, 1);
  else if ((len = identifier_length(rest))) ret = token(TokenCategory::Ident, len);
  else if ((len = directive_length(rest))) ret = token(AsmbCategory::Directive, len, 1);
  else if (rest[0] == '.') ret = token(TokenCategory::Invalid, 1);
  else if (rest.starts_with("0x") || rest.starts_with("0X")) {
    // 0x without digits is invalid.
    if ((len = integer_length(rest, Radix::Hexadecimal)) == 2) ret = token(TokenCategory::Invalid, len);
    else {
      ret = token(TokenCategory::Int, len);
      (void)std::from_chars(ret.text.data() + 2, ret.text.data() + ret.text.size(), ret.value, 16);
      ret.set_subcategory(Radix::Hexadecimal);
    }
  } else if (bits::is_ascii_digit(rest[0])) {
    ret = token(TokenCategory::Int, integer_length(rest, Radix::Decimal));
    (void)std::from_chars(ret.text.data(), ret.text.data() + ret.text.size(), ret.value, 10);
    ret.set_subcategory(Radix::Decimal);
  } else if (rest.starts_with(_opts.line_comment_leader)) {
    const auto newline = rest.find('\n');
    ret = token(TokenCategory::Comment, newline == rest.npos ? rest.size() : newline, _opts.line_comment_leader.size());
  } else if ((len = char_constant_length(rest))) ret = token(TokenCategory::Char, len, 1, 1);
  else if ((len = string_constant_length(rest))) ret = token(TokenCategory::String, len, 1, 1);
  else ret = token(TokenCategory::Invalid, 1);
  _cursor.skip(0);
  return ret;
}

std::optional<AsmbToken> match(AsmbCursor &cursor, TokenCategory c) {
  if (cursor.peek().category != c) return std::nullopt;
  return cursor.advance();
}

std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbPunct p) {
  if (!cursor.peek().is_punct(p)) return std::nullopt;
  return cursor.advance();
}

std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbCategory kind) {
  if (!cursor.peek().is_category(kind)) return std::nullopt;
  return cursor.advance();
}

bool match_line_end(AsmbCursor &cursor) {
  if (!cursor.peek().ends_line()) return false;
  cursor.advance();
  return true;
}

void skip_to_line_end(AsmbCursor &cursor, bool before_comment) {
  while (!cursor.peek().ends_line() && !(before_comment && cursor.peek().category == TokenCategory::Comment))
    cursor.advance();
}

bool input_remains(const AsmbCursor &cursor, const AsmbLexer &lexer) {
  return !cursor.lookahead().empty() || lexer.input_remains();
}

support::LocationInterval matched_interval(const AsmbCursor &cursor) {
  const auto tokens = cursor.matched();
  if (tokens.empty()) return {};
  return {tokens.front().location.span.lower(), tokens.back().location.span.upper()};
}

} // namespace pepp::tc::lex
