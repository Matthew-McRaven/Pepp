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
#include <algorithm>
#include <array>
#include <bit>
#include <expected>
#include <optional>
#include <span>
#include "core/ds/unicode/utf16.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/math/bitmanip/mask.hpp"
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

// Consume the closing quote of a literal body. Returns false if the next character is not a quote.
bool take_closing_quote(std::string_view &body, char quote) noexcept {
  if (!body.starts_with(quote)) return false;
  body.remove_prefix(1);
  return true;
}

// The code units of one literal element, up to one UTF-8 sequence or one surrogate pair.
struct CodeUnits {
  std::array<u32, 4> units{};
  u8 count = 0;

  std::span<const u32> view() const noexcept { return std::span(units).first(count); }
};

// Encode a scalar as one or more code units of the given byte width.
std::optional<CodeUnits> encode_code_point(char32_t code_point, u8 size) noexcept {
  if (size == 1) {
    std::array<char, 4> utf8;
    const auto count = bts::encode_utf8(code_point, utf8);
    if (count == 0) return std::nullopt;
    CodeUnits ret{.count = static_cast<u8>(count)};
    std::ranges::transform(std::span(utf8).first(count), ret.units.begin(), [](char c) { return static_cast<u8>(c); });
    return ret;
  }
  if (size == 2) {
    std::array<char16_t, 2> utf16;
    const auto count = bts::encode_utf16(code_point, utf16);
    if (count == 0) return std::nullopt;
    CodeUnits ret{.count = static_cast<u8>(count)};
    std::ranges::copy(std::span(utf16).first(count), ret.units.begin());
    return ret;
  }
  if (code_point > bits::mask(size)) return std::nullopt;
  return CodeUnits{{code_point}, 1};
}

// Encode an element of a string literal as code units of the given size in bytes. Returns nullopt if the element is
// malformed or too wide for the code unit size.
std::optional<CodeUnits> encode_element(const LiteralElement &element, u8 size) noexcept {
  using K = LiteralElement::Kind;
  const bool is_source = element.kind == K::Source || element.kind == K::BadSource;
  if (size == 1 && is_source) {
    // Source bytes are already UTF-8, even when malformed.
    CodeUnits ret{.count = static_cast<u8>(element.text.size())};
    std::ranges::transform(element.text, ret.units.begin(), [](char c) { return static_cast<u8>(c); });
    return ret;
  }
  switch (element.kind) {
  case K::Escape:
    if (element.value > bits::mask(size)) return std::nullopt;
    else return CodeUnits{{element.value}, 1};
  case K::Ucn:
  case K::Source: return encode_code_point(element.value, size);
  case K::BadSource:
  case K::BadEscape: break;
  }
  return std::nullopt;
}

// Write a code unit at the front of a buffer in the target's byte order, then advance the buffer past it.
void store_unit(std::span<char> &out, u32 unit, u8 size, std::endian order) noexcept {
  for (u8 i = 0; i < size; ++i)
    out[i] = static_cast<char>(unit >> (8 * (order == std::endian::big ? size - 1 - i : i)));
  out = out.subspan(size);
}

// Read the text of a string literal through its closing quote, consuming it. Returns the size of its decoded code
// units in bytes.
std::expected<std::size_t, LexError> measure_string(std::string_view &body, u8 size) {
  std::size_t bytes = 0;
  bool valid = true;
  while (const auto element = read_source_element(body, '"')) {
    if (const auto encoded = encode_element(*element, size)) bytes += encoded->count * size;
    else valid = false;
  }
  if (!take_closing_quote(body, '"')) return std::unexpected(LexError::UnclosedString);
  if (!valid) return std::unexpected(LexError::InvalidString);
  return bytes;
}

// Write the code units of a string body already accepted by the measuring pass.
void decode_string(std::string_view body, u8 size, std::endian order, std::span<char> out) noexcept {
  while (const auto element = read_source_element(body, '"')) {
    const auto encoded = encode_element(*element, size);
    for (const u32 unit : encoded->view()) store_unit(out, unit, size, order);
  }
}

} // namespace

Lexer::Lexer(CompileContext &ctx)
    : lex::LexerBase(support::SeekableData(std::string_view{})), _ctx(ctx), _text_arena(&ctx.long_arena()) {}

void Lexer::open(support::SourceFileID file) { open(file, _ctx.sources().contents(file), _ctx.long_arena()); }

void Lexer::open(std::string_view text, bts::ObjectArena &text_arena) { open({}, text, text_arena); }

void Lexer::open(support::SourceFileID file, std::string_view text, bts::ObjectArena &text_arena) {
  _source = SplicedSource(text, text_arena);
  _text = _source.text();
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
    } else if (rest().starts_with("//")) {
      skip_line_comment();
    } else if (rest().starts_with("/*")) {
      skip_block_comment();
    } else {
      return;
    }
  }
}

void Lexer::skip_line_comment() {
  const auto text = rest();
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
  const char c = _text[pos()];
  if (bits::is_ascii_digit(c) || (c == '.' && bits::is_ascii_digit(peek(1)))) return read_pp_number();
  // Match literals before identifiers so the prefixes u8, u, L, and U do not scan as names. Match identifiers before
  // punctuators so a leading \u or \U UCN does not scan as a bare backslash.
  if (auto tok = read_literal()) return *tok;
  if (auto tok = read_ident()) return *tok;
  if (auto tok = read_punct()) return *tok;
  _cursor.advance(1);
  return make_invalid(LexError::StrayCharacter);
}

std::size_t Lexer::pos() const noexcept { return _cursor.end(); }

void Lexer::advance_to(std::size_t offset) { _cursor.advance(offset - pos()); }

char Lexer::peek(std::size_t delta) const noexcept {
  return pos() + delta < _text.size() ? _text[pos() + delta] : '\0';
}

std::string_view Lexer::rest() const noexcept { return _cursor.rest(); }

std::size_t Lexer::offset_of(std::string_view view) const noexcept {
  return static_cast<std::size_t>(view.data() - _text.data());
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
  return peek(0) == '\'' && _ctx.options().std >= CStd::C23 && bits::is_ascii_ident(peek(1));
}

std::size_t Lexer::pp_number_step() const noexcept {
  const char c = peek(0);
  if (is_ident_char(c) || c == '.' || is_exponent_sign(c, _text[pos() - 1])) return 1;
  if (const auto ext = read_extended_char(rest()); ext && ext->code_point && is_extended_ident_continue(*ext->code_point))
    return ext->length;
  return at_digit_separator() ? 2 : 0;
}

Token Lexer::read_pp_number() {
  const std::size_t start = pos();
  if (_text[start] == '.') _cursor.advance(1);
  _cursor.advance(1);
  while (const auto step = pp_number_step()) _cursor.advance(step);
  return make_token(lex::category_of(CCategory::PPNum));
}

std::optional<Token> Lexer::read_ident() {
  const std::size_t start = pos();
  if (bits::is_ascii_digit(peek(0))) return std::nullopt;
  bool has_ucn = false;
  bool invalid = false;

  for (;;) {
    if (is_ident_char(peek(0))) {
      _cursor.advance(1);
      continue;
    }
    const auto ext = read_extended_char(rest());
    if (!ext) break;
    // Recover at the end of the run even after a disallowed code point.
    const auto is_allowed = pos() == start ? is_extended_ident_start : is_extended_ident_continue;
    if (!ext->code_point || !is_allowed(*ext->code_point)) invalid = true;
    has_ucn |= ext->is_ucn;
    _cursor.advance(ext->length);
  }

  if (pos() == start) return std::nullopt;
  if (invalid) return make_invalid(LexError::InvalidIdentifier);
  auto out = make_token(lex::TokenCategory::Ident);
  out.set_has_ucn(has_ucn);
  // A universal character name and its UTF-8 form are one identifier, so intern the decoded text.
  out.value = _ctx.idents().intern(has_ucn ? expand_ucns(out.text) : out.text).value;
  return out;
}

std::optional<Token> Lexer::read_punct() {
  // Amendment 1 (C94) added digraphs, and C99 is the first CStd that includes it.
  const auto match = match_punct(rest(), _ctx.options().std >= CStd::C99);
  if (!match) return std::nullopt;
  _cursor.advance(match->second);
  return make_punct(match->first);
}

std::optional<Token> Lexer::read_literal() {
  for (const auto &[prefix, enc] : literal_prefixes) {
    if (!rest().starts_with(prefix)) continue;
    if (peek(prefix.size()) == '"') return read_string(pos() + prefix.size(), enc);
    // C23 added u8 character literals.
    if (peek(prefix.size()) == '\'' && (enc != LiteralEncoding::Utf8 || _ctx.options().std >= CStd::C23))
      return read_char(prefix.size(), enc);
  }
  return std::nullopt;
}

Token Lexer::read_string(std::size_t quote_pos, LiteralEncoding enc) {
  const auto body = _text.substr(quote_pos + 1);
  const auto &layout = _ctx.layout();
  const u8 size = code_unit_size(enc, layout);

  // Measure first, so that only a well-formed literal allocates, and only its decoded size.
  auto unread = body;
  const auto bytes = measure_string(unread, size);
  advance_to(offset_of(unread));
  if (!bytes) return make_invalid(bytes.error());

  char *const decoded = *bytes ? static_cast<char *>(_text_arena->allocate(*bytes, 1)) : nullptr;
  decode_string(body, size, layout.byte_order, {decoded, *bytes});
  return make_string(enc, {decoded, *bytes});
}

Token Lexer::read_char(std::size_t prefix_size, LiteralEncoding enc) {
  const auto text = rest();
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
