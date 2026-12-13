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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/lex/lexer.hpp"
#include <optional>
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

// An encoding prefix of a string or character literal.
struct LiteralPrefix {
  std::string_view text;
  LiteralEncoding encoding;
};

// Longest prefix first, with the empty prefix last.
constexpr LiteralPrefix literal_prefixes[] = {
    {"u8", LiteralEncoding::Utf8}, {"u", LiteralEncoding::Utf16}, {"L", LiteralEncoding::Wide},
    {"U", LiteralEncoding::Utf32}, {"", LiteralEncoding::None},
};

constexpr bool is_blank(char c) noexcept { return c == ' ' || c == '\t' || c == '\v' || c == '\f'; }

// Returns true if a sign directly after an exponent letter belongs to a pp-number (e.g., 1e+2, 0x1p-3).
constexpr bool is_exponent_sign(char c, char previous) noexcept {
  return (c == '+' || c == '-') && (previous == 'e' || previous == 'E' || previous == 'p' || previous == 'P');
}

struct ScannedIdentifier {
  std::size_t length;
  bool has_ucn;
  bool valid;
};

// Include disallowed code points so the lexer reports one invalid token for the whole identifier.
ScannedIdentifier scan_identifier(std::string_view text) noexcept {
  if (text.empty() || bits::is_ascii_digit(text.front())) return {0, false, true};
  std::size_t length = 0;
  bool has_ucn = false, valid = true;
  while (length < text.size()) {
    if (is_ident_char(text[length])) ++length;
    else if (const auto ext = read_extended_char(text.substr(length))) {
      const auto is_allowed = length == 0 ? is_extended_ident_start : is_extended_ident_continue;
      if (!ext->code_point || !is_allowed(*ext->code_point)) valid = false;
      has_ucn |= ext->is_ucn, length += ext->length;
    } else break;
  }
  return {length, has_ucn, valid};
}

} // namespace

Lexer::Lexer(CompileContext &ctx)
    : lex::LexerBase(support::SeekableData(std::string_view{})), _ctx(ctx), _text_arena(&ctx.long_arena()) {}

void Lexer::open(support::SourceFileID file) { open(file, _ctx.sources().contents(file), _ctx.long_arena()); }

void Lexer::open(std::string_view text, bts::ObjectArena &text_arena) { open({}, text, text_arena); }

void Lexer::open(support::SourceFileID file, std::string_view text, bts::ObjectArena &text_arena) {
  _source = SplicedSource(text, text_arena);
  _file = file;
  _leading = Leading{};
  _text_arena = &text_arena;
  resume_at(support::SeekableData(_source.text()));
}

Token *Lexer::next_token() { return _ctx.short_arena().make<Token>(read_next()); }

Token Lexer::read_next() {
  skip_trivia();
  Token token;
  if (input_remains()) token = read_token();
  else {
    token = make_token(lex::TokenCategory::Eof);
    token.set_flag(lex::TokenFlag::AtBol);
  }
  _cursor.skip(0);
  return token;
}

void Lexer::skip_trivia() {
  _cursor.skip(0);
  while (input_remains()) {
    const char c = _cursor.peek();
    if (c == '\n') {
      _cursor.skip(1);
      _cursor.newline();
      _leading.at_bol = true;
      _leading.has_space = false;
    } else if (is_blank(c)) {
      _cursor.skip(1);
      _leading.has_space = true;
    } else if (const auto text = _cursor.rest(); text.starts_with("//")) {
      skip_line_comment();
    } else if (text.starts_with("/*")) {
      skip_block_comment();
    } else {
      return;
    }
  }
}

void Lexer::skip_line_comment() {
  const auto text = _cursor.rest();
  const auto newline = text.find('\n', 2);
  _cursor.skip(newline == text.npos ? text.size() : newline);
  // Phase 3 replaces every comment with a single space, preventing adjacent tokens from fusing.
  _leading.has_space = true;
}

void Lexer::skip_block_comment() {
  if (!scan_block_comment())
    _ctx.report({_file, _source.interval(_cursor.start(), _cursor.end())}, Severity::Error, "unclosed block comment");
  _cursor.skip(0);
  _leading.has_space = true;
}

Token Lexer::read_token() {
  using bits::is_ascii_digit;
  const auto text = _cursor.rest();
  if (const char c = _cursor.peek(); is_ascii_digit(c) || (c == '.' && text.size() > 1 && is_ascii_digit(text[1])))
    return read_pp_number();
  // Match literals before identifiers so the prefixes u8, u, L, and U do not scan as names. Match identifiers before
  // punctuators so a leading \u or \U UCN does not scan as a bare backslash.
  else if (auto tok = read_literal()) return *tok;
  else if (auto tok = read_ident()) return *tok;
  else if (auto tok = read_punct()) return *tok;
  else return _cursor.advance(1), make_invalid(LexError::StrayCharacter);
}

Token Lexer::make_token(lex::TokenCategory category) {
  Token out;
  const auto interval = _source.interval(_cursor.start(), _cursor.end());
  static_cast<lex::TokenHeader &>(out) = make_header(category, interval, _cursor.select());
  out.set_flag(lex::TokenFlag::AtBol, _leading.at_bol);
  out.set_flag(lex::TokenFlag::HasSpace, _leading.has_space);
  _leading = {.at_bol = false, .has_space = false};
  return out;
}

Token Lexer::make_invalid(LexError error) {
  auto out = make_token(lex::TokenCategory::Invalid);
  out.set_subcategory(error);
  return out;
}

Token Lexer::make_punct(Punct punct) {
  auto out = make_token(lex::TokenCategory::Punct);
  out.set_subcategory(punct);
  return out;
}

Token Lexer::make_string(LiteralEncoding enc, std::string_view decoded) {
  auto out = make_token(lex::TokenCategory::String);
  out.set_subcategory(enc);
  out.decoded_str = decoded;
  return out;
}

Token Lexer::make_char(LiteralEncoding enc, u64 val) {
  auto out = make_token(lex::TokenCategory::Char);
  out.set_subcategory(enc);
  out.value = val;
  return out;
}

bool Lexer::at_digit_separator() const noexcept {
  // Require an identifier character after a C23 digit separator so a trailing quote starts a char literal.
  const auto text = _cursor.rest();
  return text.size() > 1 && text.front() == '\'' && _ctx.options().std >= CStd::C23 && bits::is_ascii_ident(text[1]);
}

std::size_t Lexer::pp_number_step() const noexcept {
  const auto text = _cursor.rest();
  if (text.empty()) return 0;
  const char c = text.front();
  if (is_ident_char(c) || c == '.' || is_exponent_sign(c, _cursor.select().back())) return 1;
  if (const auto ext = read_extended_char(text); ext && ext->code_point && is_extended_ident_continue(*ext->code_point))
    return ext->length;
  return at_digit_separator() ? 2 : 0;
}

Token Lexer::read_pp_number() {
  if (_cursor.peek() == '.') _cursor.advance(1);
  _cursor.advance(1);
  while (const auto step = pp_number_step()) _cursor.advance(step);
  return make_token(lex::category_of(CCategory::PPNum));
}

std::optional<Token> Lexer::read_ident() {
  const auto ident = scan_identifier(_cursor.rest());
  if (ident.length == 0) return std::nullopt;
  _cursor.advance(ident.length);
  if (!ident.valid) return make_invalid(LexError::InvalidIdentifier);
  auto out = make_token(lex::TokenCategory::Ident);
  out.set_has_ucn(ident.has_ucn);
  // A universal character name and its UTF-8 form are one identifier, so intern the decoded text.
  out.value = _ctx.idents().intern(ident.has_ucn ? expand_ucns(out.text) : out.text).value;
  return out;
}

std::optional<Token> Lexer::read_punct() {
  // Amendment 1 (C94) added digraphs, and C99 is the first CStd that includes it.
  const auto match = match_punct(_cursor.rest(), _ctx.options().std >= CStd::C99);
  if (!match) return std::nullopt;
  _cursor.advance(match->second);
  return make_punct(match->first);
}

std::optional<Token> Lexer::read_literal() {
  const auto text = _cursor.rest();
  for (const auto &[prefix, enc] : literal_prefixes) {
    if (text.size() <= prefix.size() || !text.starts_with(prefix)) continue;
    const char quote = text[prefix.size()];
    if (quote == '"') return read_string(prefix.size(), enc);
    // C23 added u8 character literals.
    if (quote == '\'' && (enc != LiteralEncoding::Utf8 || _ctx.options().std >= CStd::C23))
      return read_char(prefix.size(), enc);
  }
  return std::nullopt;
}

Token Lexer::read_string(std::size_t prefix_size, LiteralEncoding enc) {
  const auto text = _cursor.rest();
  auto body = text.substr(prefix_size + 1);
  const auto value = read_string_value(body, enc, _ctx.layout(), *_text_arena);
  _cursor.advance(text.size() - body.size());
  if (!value) return make_invalid(value.error());
  return make_string(enc, *value);
}

Token Lexer::read_char(std::size_t prefix_size, LiteralEncoding enc) {
  const auto text = _cursor.rest();
  auto body = text.substr(prefix_size + 1);
  const auto value = read_char_value(body, enc, _ctx.layout());
  _cursor.advance(text.size() - body.size());
  if (!value) return make_invalid(value.error());
  return make_char(enc, *value);
}

std::vector<Token> lex_text(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena) {
  Lexer lexer(ctx);
  lexer.open(text, text_arena);
  std::vector<Token> out;
  for (const Token *tok = lexer.next_token(); !tok->is_eof(); tok = lexer.next_token()) out.push_back(*tok);
  return out;
}

std::optional<Token> lex_single_token(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena) {
  const auto tokens = lex_text(ctx, text, text_arena);
  if (tokens.size() != 1) return std::nullopt;
  return tokens.front();
}

} // namespace pepp::tc::c
