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
#include <cstring>
#include <optional>
#include <span>
#include "core/ds/utf8.hpp"
#include "core/langs/c/lex/escape.hpp"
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

// Returns the size in bytes of one code unit of a literal with the given encoding.
u8 unit_size(LiteralEncoding enc, const DataLayout &layout) noexcept {
  switch (enc) {
  case LiteralEncoding::None:
  case LiteralEncoding::Utf8: return 1;
  case LiteralEncoding::Utf16: return 2;
  case LiteralEncoding::Utf32: return 4;
  case LiteralEncoding::Wide: return layout.int_spec(layout.wchar_type).size;
  }
  return 1;
}

// A source character, with CRLF and a lone CR folded to \n, and the number of raw bytes it spans.
struct RawChar {
  char value;
  std::size_t width;
};

RawChar raw_char_at(std::string_view raw, std::size_t index) noexcept {
  if (raw[index] != '\r') return {raw[index], 1};
  return {'\n', index + 1 < raw.size() && raw[index + 1] == '\n' ? 2u : 1u};
}

constexpr bool is_blank(char c) noexcept { return c == ' ' || c == '\t' || c == '\v' || c == '\f'; }

// Returns true if a sign directly after an exponent letter belongs to a pp-number (e.g., 1e+2, 0x1p-3).
constexpr bool is_exponent_sign(char c, char previous) noexcept {
  return (c == '+' || c == '-') && (previous == 'e' || previous == 'E' || previous == 'p' || previous == 'P');
}

// How one character of a string or character literal body was spelled.
enum class ElementKind : u8 { Source, Escape, Ucn, BadSource, BadEscape };

// One character of a literal body. The value is a code point for a source character or UCN, otherwise a code unit.
struct LiteralElement {
  ElementKind kind;
  u32 value = 0;
};

// Read one character of a literal body, which is a source character or a backslash and its escape sequence.
LiteralElement read_element(std::string_view &body) noexcept {
  if (body.front() == '\\') {
    body.remove_prefix(1);
    const auto escape = read_escape(body);
    if (!escape) return {ElementKind::BadEscape};
    return {escape->is_ucn ? ElementKind::Ucn : ElementKind::Escape, escape->value};
  }
  if (const auto decoded = bts::decode_utf8(body)) {
    body.remove_prefix(decoded->length);
    return {ElementKind::Source, decoded->code_point};
  }
  body.remove_prefix(1);
  return {ElementKind::BadSource};
}

// Call a visitor with each character of a literal body and its spelling, stopping after the closing quote. Returns
// false if the line ends before the quote.
template <typename Visit> bool for_each_element(std::string_view &body, char quote, Visit &&visit) {
  while (!body.empty() && body.front() != '\n') {
    if (body.front() == quote) {
      body.remove_prefix(1);
      return true;
    }
    const auto before = body;
    const auto element = read_element(body);
    visit(element, before.substr(0, before.size() - body.size()));
  }
  return false;
}

// The code units of one literal element, up to one UTF-8 sequence or one surrogate pair.
struct CodeUnits {
  std::array<u32, 4> units{};
  u8 count = 0;

  std::span<const u32> view() const noexcept { return std::span(units).first(count); }
};

// Encode a code point as UTF-8 for byte units, or as a surrogate pair for 16-bit units. Returns nullopt if the code
// point is invalid or too wide for the code unit size.
std::optional<CodeUnits> encode_code_point(char32_t code_point, u8 size) noexcept {
  if (size == 1) {
    std::array<char, 4> utf8;
    const auto count = bts::encode_utf8(code_point, utf8);
    if (count == 0) return std::nullopt;
    CodeUnits ret{.count = static_cast<u8>(count)};
    std::ranges::transform(std::span(utf8).first(count), ret.units.begin(), [](char c) { return static_cast<u8>(c); });
    return ret;
  }
  if (size == 2 && code_point > 0xFFFF && code_point <= 0x10FFFF) {
    const u32 offset = code_point - 0x10000;
    return CodeUnits{{0xD800 + (offset >> 10), 0xDC00 + (offset & 0x3FF)}, 2};
  }
  if (code_point > bits::mask(size)) return std::nullopt;
  return CodeUnits{{code_point}, 1};
}

// Encode an element of a string literal as code units of the given size in bytes. Returns nullopt if the element is
// malformed or too wide for the code unit size.
std::optional<CodeUnits> encode_element(const LiteralElement &element, std::string_view spelling, u8 size) noexcept {
  const bool is_source = element.kind == ElementKind::Source || element.kind == ElementKind::BadSource;
  if (size == 1 && is_source) {
    // Source bytes are already UTF-8, even when malformed.
    CodeUnits ret{.count = static_cast<u8>(spelling.size())};
    std::ranges::transform(spelling, ret.units.begin(), [](char c) { return static_cast<u8>(c); });
    return ret;
  }
  switch (element.kind) {
  case ElementKind::Escape:
    if (element.value > bits::mask(size)) return std::nullopt;
    return CodeUnits{{element.value}, 1};
  case ElementKind::Ucn:
  case ElementKind::Source: return encode_code_point(element.value, size);
  case ElementKind::BadSource:
  case ElementKind::BadEscape: break;
  }
  return std::nullopt;
}

// Write a code unit at the front of a buffer in the target's byte order, then advance the buffer past it.
void store_unit(std::span<char> &out, u32 unit, u8 size, std::endian order) noexcept {
  for (u8 i = 0; i < size; ++i)
    out[i] = static_cast<char>(unit >> (8 * (order == std::endian::big ? size - 1 - i : i)));
  out = out.subspan(size);
}

// The limits on the characters of a character constant.
struct CharRules {
  // Largest value of each kind of character.
  u64 escape_max, ucn_max, source_max;
  // Size in bytes of the constant's value.
  u8 width;
  // A plain constant packs several characters into an int. Any other holds one code unit.
  bool packs;

  u64 max_of(ElementKind kind) const noexcept {
    switch (kind) {
    case ElementKind::Escape: return escape_max;
    case ElementKind::Ucn: return ucn_max;
    case ElementKind::Source: return source_max;
    case ElementKind::BadSource:
    case ElementKind::BadEscape: break;
    }
    return 0;
  }
};

CharRules char_rules(LiteralEncoding enc, const DataLayout &layout) noexcept {
  const bool plain = enc == LiteralEncoding::None;
  const bool bytes = plain || enc == LiteralEncoding::Utf8;
  const u8 width = plain ? layout.int_spec(IntKind::Int).size : unit_size(enc, layout);
  // Per C23 6.4.4.4, a u8 literal holds a source character only if it is one UTF-8 code unit.
  // Plain literals apply the same limit to source characters but accept universal character names up to 0xFF.
  const u64 escape_max = bytes ? 0xFF : bits::mask(width);
  return {escape_max, plain ? 0xFF : (bytes ? 0x7F : escape_max), bytes ? 0x7F : escape_max, width, plain};
}

} // namespace

Lexer::Lexer(CompileContext &ctx)
    : lex::LexerBase(support::SeekableData(std::string_view{})), _ctx(ctx), _text_arena(&ctx.long_arena()) {}

void Lexer::open(support::SourceFileID file) { open(file, _ctx.sources().contents(file), _ctx.long_arena()); }

void Lexer::open(std::string_view text) { open(text, _ctx.long_arena()); }

void Lexer::open(std::string_view text, bts::ObjectArena &text_arena) { open({}, text, text_arena); }

void Lexer::open(support::SourceFileID file, std::string_view text, bts::ObjectArena &text_arena) {
  _file = file;
  _leading = Leading{};
  _text_arena = &text_arena;
  prepare_source(text, text_arena);
  resume_at(support::SeekableData(_text));
}

TokenList Lexer::tokenize(support::SourceFileID file) {
  open(file);
  return drain();
}

TokenList Lexer::tokenize(std::string_view text) {
  open(text);
  return drain();
}

TokenList Lexer::tokenize(std::string_view text, bts::ObjectArena &text_arena) {
  open(text, text_arena);
  return drain();
}

TokenList Lexer::drain() {
  TokenList out;
  auto &arena = _ctx.short_arena();
  for (;;) {
    Token *tok = arena.make<Token>();
    lex_into(*tok);
    if (tok->category == lex::TokenCategory::Eof) {
      out.end_with(tok);
      return out;
    }
    out.push_back(tok);
  }
}

void Lexer::prepare_source(std::string_view raw, bts::ObjectArena &text_arena) {
  // Splicing and CRLF folding never grow the buffer, so +1 covers a synthesized trailing '\n'.
  auto *out = static_cast<char *>(text_arena.allocate(raw.size() + 1, 1));
  std::size_t len = 0;
  _splices.reset();

  std::size_t i = 0;
  // Replace a byte-order mark with spaces so first-line columns count bytes from the file start.
  if (constexpr std::string_view bom = "\xEF\xBB\xBF"; raw.starts_with(bom)) {
    std::memset(out, ' ', bom.size());
    len = i = bom.size();
  }
  while (i < raw.size()) {
    const auto [c, width] = raw_char_at(raw, i);
    i += width;
    if (c == '\\' && i < raw.size()) {
      if (const auto next = raw_char_at(raw, i); next.value == '\n') {
        i += next.width;
        _splices.add_line(len);
        continue;
      }
    }
    out[len++] = c;
    if (c == '\n') _splices.add_line(len);
  }
  // Append the trailing newline required by C23 5.1.1.2. It also ends line comments and unclosed literals.
  if (len == 0 || out[len - 1] != '\n') {
    out[len++] = '\n';
    _splices.add_line(len);
  }
  _text = std::string_view(out, len);
}

Token Lexer::next_token() {
  Token tok;
  lex_into(tok);
  return tok;
}

void Lexer::lex_into(Token &out) {
  skip_trivia();
  if (!input_remains()) {
    make_token(out, lex::TokenCategory::Eof, pos(), pos());
    out.set_flag(lex::TokenFlag::AtBol);
    return;
  }
  read_token(out);
}

void Lexer::skip_trivia() {
  while (input_remains()) {
    const char c = _text[pos()];
    if (c == '\n') {
      _cursor.advance(1);
      _leading.at_bol = true;
      _leading.has_space = false;
    } else if (is_blank(c)) {
      _cursor.advance(1);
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
  const auto newline = _text.find('\n', pos() + 2);
  advance_to(newline == std::string_view::npos ? _text.size() : newline);
  // Phase 3 replaces every comment with a single space, preventing adjacent tokens from fusing.
  _leading.has_space = true;
}

void Lexer::skip_block_comment() {
  const std::size_t start = pos();
  const auto close = _text.find("*/", start + 2);
  if (close == std::string_view::npos) {
    // Skip to EOF so an unclosed comment reports one error instead of lexing its body as tokens.
    advance_to(_text.size());
    _ctx.report(location(start, pos()), Severity::Error, "unclosed block comment");
  } else {
    advance_to(close + 2);
  }
  _leading.has_space = true;
}

void Lexer::read_token(Token &out) {
  const char c = _text[pos()];
  if (bits::is_ascii_digit(c) || (c == '.' && bits::is_ascii_digit(peek(1)))) {
    read_pp_number(out);
    return;
  }
  // Match literals before identifiers so the prefixes u8, u, L, and U do not scan as names. Match identifiers before
  // punctuators so a leading \u or \U UCN does not scan as a bare backslash.
  if (try_read_literal(out) || try_read_ident(out) || try_read_punct(out)) return;
  const std::size_t start = pos();
  _cursor.advance(1);
  make_invalid(out, LexError::StrayCharacter, start, pos());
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

void Lexer::make_token(Token &out, lex::TokenCategory category, std::size_t start, std::size_t end) {
  out.category = category;
  out.text = _text.substr(start, end - start);
  out.set_flag(lex::TokenFlag::AtBol, _leading.at_bol);
  out.set_flag(lex::TokenFlag::HasSpace, _leading.has_space);
  out.location = location(start, end);
  out.display_line = _splices.row(start) + 1;
  out.display_file = _file;
  _leading = {.at_bol = false, .has_space = false};
}

void Lexer::make_invalid(Token &out, LexError error, std::size_t start, std::size_t end) {
  make_token(out, lex::TokenCategory::Invalid, start, end);
  out.set_subcategory(error);
}

void Lexer::make_punct(Token &out, Punct punct, std::size_t start, std::size_t end) {
  make_token(out, lex::TokenCategory::Punct, start, end);
  out.set_subcategory(punct);
}

void Lexer::make_string(Token &out, LiteralEncoding enc, std::size_t start, std::size_t end,
                        std::string_view decoded) {
  make_token(out, lex::TokenCategory::String, start, end);
  out.set_subcategory(enc);
  out.decoded_str = decoded;
}

void Lexer::make_char(Token &out, LiteralEncoding enc, std::size_t start, std::size_t end, u64 val) {
  make_token(out, lex::TokenCategory::Char, start, end);
  out.set_subcategory(enc);
  out.value = val;
}

void Lexer::SpliceMap::reset() { _starts.assign(1, 0); }

void Lexer::SpliceMap::add_line(std::size_t offset) { _starts.push_back(offset); }

u32 Lexer::SpliceMap::row(std::size_t offset) const noexcept {
  // Empty physical lines (e.g., a lone backslash-newline) share a start, so take the last line at or before offset.
  const auto next = std::upper_bound(_starts.begin(), _starts.end(), offset);
  return static_cast<u32>(next - _starts.begin() - 1);
}

support::Location Lexer::SpliceMap::location(u32 row, std::size_t offset) const noexcept {
  const auto clamp = [](std::size_t v) { return static_cast<u32>(std::min<std::size_t>(v, support::Location::MAX)); };
  return {clamp(row), clamp(offset - _starts[row])};
}

support::SourceLocation Lexer::location(std::size_t start, std::size_t end) const noexcept {
  // End on the row of the token's last byte, so a token before a splice does not end on the next row.
  const u32 end_row = _splices.row(end > start ? end - 1 : start);
  const auto lower = _splices.location(_splices.row(start), start);
  return {_file, support::LocationInterval(lower, _splices.location(end_row, end))};
}

bool Lexer::at_digit_separator() const noexcept {
  // Require an identifier character after a C23 digit separator so a trailing quote starts a char literal.
  return peek(0) == '\'' && _ctx.options().std >= CStd::C23 && bits::is_ascii_ident(peek(1));
}

std::size_t Lexer::pp_number_step() const noexcept {
  const char c = peek(0);
  if (is_ident_char(c) || c == '.' || is_exponent_sign(c, _text[pos() - 1])) return 1;
  if (const auto ext = read_extended_char(rest()); ext && ext->code_point && bts::is_xid_continue(*ext->code_point))
    return ext->length;
  return at_digit_separator() ? 2 : 0;
}

void Lexer::read_pp_number(Token &out) {
  const std::size_t start = pos();
  if (_text[start] == '.') _cursor.advance(1);
  _cursor.advance(1);
  while (const auto step = pp_number_step()) _cursor.advance(step);
  make_token(out, lex::category_of(CCategory::PPNum), start, pos());
}

bool Lexer::try_read_ident(Token &out) {
  const std::size_t start = pos();
  if (bits::is_ascii_digit(peek(0))) return false;
  bool has_ucn = false;
  bool invalid = false;

  for (;;) {
    if (is_ident_char(peek(0))) {
      _cursor.advance(1);
      continue;
    }
    const auto ext = read_extended_char(rest());
    if (!ext) break;
    // Absorb characters outside XID so that the whole run becomes one invalid token.
    const auto is_xid = (pos() == start) ? bts::is_xid_start : bts::is_xid_continue;
    if (!ext->code_point || !is_xid(*ext->code_point)) invalid = true;
    has_ucn |= ext->is_ucn;
    _cursor.advance(ext->length);
  }

  if (pos() == start) return false;
  if (invalid) {
    make_invalid(out, LexError::InvalidIdentifier, start, pos());
    return true;
  }
  make_token(out, lex::TokenCategory::Ident, start, pos());
  out.set_has_ucn(has_ucn);
  return true;
}

bool Lexer::try_read_punct(Token &out) {
  // Amendment 1 (C94) added digraphs, and C99 is the first CStd that includes it.
  const auto match = match_punct(rest(), _ctx.options().std >= CStd::C99);
  if (!match) return false;
  const std::size_t start = pos();
  _cursor.advance(match->second);
  make_punct(out, match->first, start, pos());
  return true;
}

bool Lexer::try_read_literal(Token &out) {
  for (const auto &[prefix, enc] : literal_prefixes) {
    if (!rest().starts_with(prefix)) continue;
    const std::size_t quote_pos = pos() + prefix.size();
    if (peek(prefix.size()) == '"') {
      read_string(out, pos(), quote_pos, enc);
      return true;
    }
    // C23 added u8 character literals.
    if (peek(prefix.size()) == '\'' && (enc != LiteralEncoding::Utf8 || _ctx.options().std >= CStd::C23)) {
      read_char(out, pos(), quote_pos, enc);
      return true;
    }
  }
  return false;
}

void Lexer::read_string(Token &out, std::size_t start, std::size_t quote_pos, LiteralEncoding enc) {
  const auto body = _text.substr(quote_pos + 1);
  const auto &layout = _ctx.layout();
  const u8 size = unit_size(enc, layout);

  // Measure first, so that only a well-formed literal allocates, and only its decoded size.
  auto unread = body;
  std::size_t bytes = 0;
  bool valid = true;
  const bool closed = for_each_element(unread, '"', [&](const LiteralElement &element, std::string_view spelling) {
    if (const auto encoded = encode_element(element, spelling, size)) bytes += encoded->count * size;
    else valid = false;
  });
  advance_to(offset_of(unread));
  if (!closed) {
    make_invalid(out, LexError::UnclosedString, start, pos());
    return;
  }
  if (!valid) {
    make_invalid(out, LexError::InvalidString, start, pos());
    return;
  }

  char *const decoded = bytes ? static_cast<char *>(_text_arena->allocate(bytes, 1)) : nullptr;
  std::span<char> dest(decoded, bytes);
  unread = body;
  for_each_element(unread, '"', [&](const LiteralElement &element, std::string_view spelling) {
    const auto encoded = encode_element(element, spelling, size);
    for (const u32 unit : encoded->view()) store_unit(dest, unit, size, layout.byte_order);
  });
  make_string(out, enc, start, pos(), {decoded, bytes});
}

void Lexer::read_char(Token &out, std::size_t start, std::size_t quote_pos, LiteralEncoding enc) {
  auto body = _text.substr(quote_pos + 1);
  if (body.starts_with('\'') || body.starts_with('\n')) {
    if (body.starts_with('\'')) body.remove_prefix(1);
    advance_to(offset_of(body));
    make_invalid(out, LexError::EmptyChar, start, pos());
    return;
  }

  const auto &layout = _ctx.layout();
  const auto rules = char_rules(enc, layout);
  u64 value = 0;
  std::size_t count = 0;
  bool valid = true;
  const bool closed = for_each_element(body, '\'', [&](const LiteralElement &element, std::string_view) {
    u64 ch = 0;
    if (element.kind == ElementKind::BadSource || element.kind == ElementKind::BadEscape) valid = false;
    else {
      ch = element.value;
      if (ch > rules.max_of(element.kind)) valid = false;
    }
    value = rules.packs ? (value << 8) | (ch & 0xFF) : ch;
    ++count;
  });

  advance_to(offset_of(body));
  if (!closed) {
    make_invalid(out, LexError::UnclosedChar, start, pos());
    return;
  }
  // Only a plain literal may hold several characters, at most one per byte of int.
  if (!valid || count > (rules.packs ? rules.width : 1u)) {
    make_invalid(out, LexError::InvalidChar, start, pos());
    return;
  }
  // Sign-extend a single plain char so that 16-bit and 32-bit targets get the right int bit pattern.
  if (rules.packs && count == 1 && layout.char_is_signed)
    value = bits::sign_extend(value, 1) & bits::mask(rules.width);
  make_char(out, enc, start, pos(), value);
}

} // namespace pepp::tc::c
