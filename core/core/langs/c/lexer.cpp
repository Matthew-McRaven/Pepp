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

#include "core/langs/c/lexer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstring>
#include <limits>
#include <span>
#include "core/ds/utf8.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

// A byte buffer in arena memory with a fixed capacity. Appends must not exceed it.
class ArenaBuffer {
public:
  ArenaBuffer(bts::ObjectArena &arena, std::size_t capacity)
      : _bytes(static_cast<char *>(arena.allocate(capacity, 1)), capacity) {}

  void put_byte(char byte) noexcept {
    assert(_len < _bytes.size());
    _bytes[_len++] = byte;
  }
  // Appends the low size bytes of value, most significant first if order is big-endian.
  void put(u32 value, u8 size, std::endian order) noexcept {
    for (u8 i = 0; i < size; ++i) {
      const u8 byte = (order == std::endian::big) ? size - 1 - i : i;
      put_byte(static_cast<char>(value >> (8 * byte)));
    }
  }
  // Appends code_point as UTF-8, returning false for surrogates and out-of-range values.
  bool put_utf8(char32_t code_point) noexcept {
    std::array<char, 4> utf8{};
    const auto n = bts::encode_utf8(code_point, utf8);
    assert(_len + n <= _bytes.size());
    std::ranges::copy(std::span(utf8).first(n), _bytes.subspan(_len).begin());
    _len += n;
    return n != 0;
  }
  std::string_view view() const noexcept { return {_bytes.data(), _len}; }

private:
  std::span<char> _bytes;
  std::size_t _len = 0;
};

// Reads up to max_count digits in the given radix from the front of input.
// Returns nullopt if there are no digits or the value exceeds max.
std::optional<u32> read_digits(std::string_view &input, u8 radix, u32 max,
                               std::size_t max_count = std::string_view::npos) noexcept {
  u64 value = 0;
  std::size_t count = 0;
  for (; count < max_count && !input.empty(); ++count) {
    const auto digit = bits::from_hex(input.front());
    if (!digit || *digit >= radix) break;
    // Saturate past max so that long digit runs cannot overflow.
    value = std::min<u64>(value * radix + *digit, u64{max} + 1);
    input.remove_prefix(1);
  }
  if (count == 0 || value > max) return std::nullopt;
  return static_cast<u32>(value);
}

// Reads {digits} from the front of input. Returns nullopt if the braces or digits are malformed.
std::optional<u32> read_braced_digits(std::string_view &input, u8 radix, u32 max) noexcept {
  if (!input.starts_with('{')) return std::nullopt;
  input.remove_prefix(1);
  const auto value = read_digits(input, radix, max);
  if (!input.starts_with('}')) return std::nullopt;
  input.remove_prefix(1);
  return value;
}

// Reads a \uXXXX, \UXXXXXXXX, or C23 \u{...} universal character name from just after the '\'.
// Returns nullopt if it is malformed.
std::optional<char32_t> read_ucn(std::string_view &input) noexcept {
  const bool short_form = input.starts_with('u');
  if (!short_form && !input.starts_with('U')) return std::nullopt;
  input.remove_prefix(1);

  std::optional<u32> value;
  if (short_form && input.starts_with('{')) {
    value = read_braced_digits(input, 16, 0x10FFFF);
  } else {
    const std::size_t digits = short_form ? 4 : 8;
    const auto before = input.size();
    value = read_digits(input, 16, std::numeric_limits<u32>::max(), digits);
    if (before - input.size() != digits) return std::nullopt;
  }
  if (!value || *value > 0x10FFFF || (*value >= 0xD800 && *value <= 0xDFFF)) return std::nullopt;
  return static_cast<char32_t>(*value);
}

// Returns true for ASCII identifier characters, including the GNU $ extension.
constexpr bool is_ident_char(char c) noexcept { return bits::is_ascii_ident(c) || c == '$'; }

// A UTF-8 sequence or universal character name found where an identifier character may appear.
struct ExtendedChar {
  // Empty if the spelling is malformed.
  std::optional<char32_t> code_point;
  // Bytes spelling the character in the source. At least 1.
  std::size_t length;
  bool is_ucn;
};

// Reads the UTF-8 sequence or universal character name at the front of text.
// Returns nullopt for empty text or for an ASCII first character that does not start a universal character name.
std::optional<ExtendedChar> read_extended_char(std::string_view text) noexcept {
  if (text.starts_with("\\u") || text.starts_with("\\U")) {
    auto view = text.substr(1);
    const auto ucn = read_ucn(view);
    return ExtendedChar{ucn, static_cast<std::size_t>(view.data() - text.data()), true};
  }
  if (text.empty() || static_cast<u8>(text.front()) < 0x80) return std::nullopt;
  if (const auto decoded = bts::decode_utf8(text)) return ExtendedChar{decoded->code_point, decoded->length, false};
  return ExtendedChar{std::nullopt, 1, false};
}

// The value of one escape sequence. A universal character name gives a code point.
// Any other escape gives one code unit.
struct Escape {
  u32 value;
  bool is_ucn = false;
};

// Reads a C escape sequence starting after '\', or nullopt if it is malformed.
std::optional<Escape> read_escape(std::string_view &input) noexcept {
  // A file ending in a backslash leaves it before the synthesized newline.
  if (input.empty() || input.front() == '\n') return std::nullopt;
  if (input.starts_with('u') || input.starts_with('U')) {
    if (const auto ucn = read_ucn(input)) return Escape{*ucn, true};
    return std::nullopt;
  }

  constexpr u32 u32_max = std::numeric_limits<u32>::max();
  std::optional<u32> value;
  const char ch = input.front();
  if (input.starts_with("o{") || input.starts_with("x{")) {
    input.remove_prefix(1);
    value = read_braced_digits(input, ch == 'o' ? 8 : 16, u32_max);
  } else if (ch == 'x') {
    input.remove_prefix(1);
    value = read_digits(input, 16, u32_max);
  } else if (ch >= '0' && ch <= '7') {
    value = read_digits(input, 8, u32_max, 3);
  } else {
    input.remove_prefix(1);
    switch (ch) {
    case 'a': value = '\a'; break;
    case 'b': value = '\b'; break;
    case 't': value = '\t'; break;
    case 'n': value = '\n'; break;
    case 'v': value = '\v'; break;
    case 'f': value = '\f'; break;
    case 'r': value = '\r'; break;
    case 'e': value = 27; break;
    default: value = static_cast<u8>(ch); break;
    }
  }
  if (!value) return std::nullopt;
  return Escape{*value};
}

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

// Returns the size in bytes of one code unit of a literal with encoding enc.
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

} // namespace

Lexer::Lexer(CompileContext &ctx) : _ctx(ctx) {}

TokenList Lexer::tokenize(support::SourceFileID file_id) {
  _in = Input{.file = file_id};
  prepare_source(*_ctx.sources().contents(file_id));
  return run();
}

TokenList Lexer::tokenize_string(std::string name, std::string contents) {
  auto id = _ctx.sources().append(std::move(name), std::make_shared<const std::string>(std::move(contents)));
  return tokenize(id);
}

void Lexer::prepare_source(std::string_view raw) {
  // Splicing and CRLF folding never grow the buffer, so +1 covers a synthesized trailing '\n'.
  auto *out = static_cast<char *>(_ctx.arena().allocate(raw.size() + 1, 1));
  std::size_t len = 0;
  _lines.reset();

  auto next_char = [&](std::size_t &idx) -> char {
    char c = raw[idx++];
    if (c == '\r') {
      if (idx < raw.size() && raw[idx] == '\n') ++idx;
      return '\n';
    }
    return c;
  };

  std::size_t i = 0;
  // Replace a byte-order mark with spaces so first-line columns count bytes from the file start.
  if (constexpr std::string_view bom = "\xEF\xBB\xBF"; raw.starts_with(bom)) {
    std::memset(out, ' ', bom.size());
    len = i = bom.size();
  }
  while (i < raw.size()) {
    const char c = next_char(i);
    if (c == '\\' && i < raw.size()) {
      std::size_t probe = i;
      if (next_char(probe) == '\n') {
        i = probe;
        _lines.add_line(len);
        continue;
      }
    }
    out[len++] = c;
    if (c == '\n') _lines.add_line(len);
  }
  // Append the trailing newline required by C23 5.1.1.2. It also ends line comments and unclosed literals.
  if (len == 0 || out[len - 1] != '\n') {
    out[len++] = '\n';
    _lines.add_line(len);
  }
  _in.text = std::string_view(out, len);
}

TokenList Lexer::run() {
  Token head{};
  Token *cur = &head;

  while (_in.pos < _in.text.size()) {
    const char c = _in.text[_in.pos];
    if (c == '\n') {
      ++_in.pos;
      _in.at_bol = true;
      _in.has_space = false;
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\v' || c == '\f') {
      ++_in.pos;
      _in.has_space = true;
      continue;
    }
    if (rest().starts_with("//")) {
      const auto nl = _in.text.find('\n', _in.pos + 2);
      _in.pos = (nl == std::string_view::npos) ? _in.text.size() : nl;
      // Phase 3 replaces every comment with a single space, preventing adjacent tokens from fusing.
      _in.has_space = true;
      continue;
    }
    if (rest().starts_with("/*")) {
      const std::size_t start = _in.pos;
      const auto close = _in.text.find("*/", _in.pos + 2);
      if (close == std::string_view::npos) {
        // Skip to EOF so an unclosed comment reports one error instead of lexing its body as tokens.
        _in.pos = _in.text.size();
        _ctx.report(location(start, _in.pos), Severity::Error, "unclosed block comment");
      } else {
        _in.pos = close + 2;
      }
      _in.has_space = true;
      continue;
    }

    if (bits::is_ascii_digit(c) || (c == '.' && bits::is_ascii_digit(peek(1)))) {
      cur = cur->next = read_pp_number();
      continue;
    }

    // Match string and char encoding prefixes before identifiers so u8, u, L, and U do not scan as names.
    if (auto *literal = try_read_literal()) {
      cur = cur->next = literal;
      continue;
    }

    // Match identifiers before punctuators so a leading \u or \U UCN does not scan as a bare backslash.
    if (auto *ident = try_read_ident()) {
      cur = cur->next = ident;
      continue;
    }

    if (auto *punct = try_read_punct()) {
      cur = cur->next = punct;
      continue;
    }

    const std::size_t start = _in.pos++;
    cur = cur->next = make_invalid(LexError::StrayCharacter, start, _in.pos);
  }

  Token *tail = (cur != &head) ? cur : nullptr;
  Token *eof = make_token(lex::TokenCategory::Eof, _in.pos, _in.pos);
  eof->set_flag(lex::token_flag::AtBol);
  cur->next = eof;
  return {head.next, tail};
}

char Lexer::peek(std::size_t delta) const noexcept {
  return _in.pos + delta < _in.text.size() ? _in.text[_in.pos + delta] : '\0';
}

std::string_view Lexer::rest() const noexcept { return _in.text.substr(_in.pos); }

std::size_t Lexer::offset_of(std::string_view view) const noexcept {
  return static_cast<std::size_t>(view.data() - _in.text.data());
}

Token *Lexer::make_token(lex::TokenCategory category, std::size_t start, std::size_t end) {
  auto *tok = _ctx.arena().make<Token>();
  tok->category = category;
  tok->text = _in.text.substr(start, end - start);
  tok->set_flag(lex::token_flag::AtBol, _in.at_bol);
  tok->set_flag(lex::token_flag::HasSpace, _in.has_space);
  tok->location = location(start, end);
  tok->display_line = _lines.row(start) + 1;
  tok->display_file = _in.file;
  _in.at_bol = false;
  _in.has_space = false;
  return tok;
}

Token *Lexer::make_invalid(LexError error, std::size_t start, std::size_t end) {
  Token *tok = make_token(lex::TokenCategory::Invalid, start, end);
  tok->set_subcategory(error);
  return tok;
}

Token *Lexer::make_punct(Punct punct, std::size_t start, std::size_t end) {
  Token *tok = make_token(lex::TokenCategory::Punct, start, end);
  tok->set_subcategory(punct);
  return tok;
}

Token *Lexer::make_string(LiteralEncoding enc, std::size_t start, std::size_t end, std::string_view decoded) {
  Token *tok = make_token(lex::TokenCategory::String, start, end);
  tok->set_subcategory(enc);
  tok->decoded_str = decoded;
  return tok;
}

Token *Lexer::make_char(LiteralEncoding enc, std::size_t start, std::size_t end, u64 val) {
  Token *tok = make_token(lex::TokenCategory::Char, start, end);
  tok->set_subcategory(enc);
  tok->value = val;
  return tok;
}

void Lexer::LineMap::reset() { _starts.assign(1, 0); }

void Lexer::LineMap::add_line(std::size_t offset) { _starts.push_back(offset); }

u32 Lexer::LineMap::row(std::size_t offset) const noexcept {
  // Empty physical lines (e.g., a lone backslash-newline) share a start, so take the last line at or before offset.
  const auto next = std::upper_bound(_starts.begin(), _starts.end(), offset);
  return static_cast<u32>(next - _starts.begin() - 1);
}

support::Location Lexer::LineMap::location(u32 row, std::size_t offset) const noexcept {
  const auto clamp = [](std::size_t v) { return static_cast<u16>(std::min<std::size_t>(v, support::Location::MAX)); };
  return {clamp(row), clamp(offset - _starts[row])};
}

support::SourceLocation Lexer::location(std::size_t start, std::size_t end) const noexcept {
  // End on the row of the token's last byte, so a token before a splice does not end on the next row.
  const u32 end_row = _lines.row(end > start ? end - 1 : start);
  const auto lower = _lines.location(_lines.row(start), start);
  return {_in.file, support::LocationInterval(lower, _lines.location(end_row, end))};
}

Token *Lexer::read_pp_number() {
  const std::size_t start = _in.pos;
  if (_in.text[_in.pos] == '.') ++_in.pos;
  ++_in.pos;
  while (_in.pos < _in.text.size()) {
    const char c = _in.text[_in.pos];
    if (is_ident_char(c) || c == '.') {
      ++_in.pos;
      continue;
    }
    if (const auto ext = read_extended_char(rest()); ext && ext->code_point && bts::is_xid_continue(*ext->code_point)) {
      _in.pos += ext->length;
      continue;
    }
    if ((c == '+' || c == '-') && _in.pos > start) {
      // C23 6.4.8 pp-numbers absorb exponent signs (e.g., 1e+2, 0x1p-3), while 1+2 stays three tokens.
      const char prev = _in.text[_in.pos - 1];
      if (prev == 'e' || prev == 'E' || prev == 'p' || prev == 'P') {
        ++_in.pos;
        continue;
      }
    }
    // Require an identifier character after a C23 digit separator so a trailing quote starts a char literal.
    if (c == '\'' && _ctx.options().std >= CStd::C23 && _in.pos + 1 < _in.text.size() &&
        bits::is_ascii_ident(_in.text[_in.pos + 1])) {
      _in.pos += 2;
      continue;
    }
    break;
  }
  return make_token(lex::TokenCategory::PPNum, start, _in.pos);
}

Token *Lexer::try_read_ident() {
  const std::size_t start = _in.pos;
  bool has_ucn = false;
  bool invalid = false;

  while (_in.pos < _in.text.size()) {
    const char c = _in.text[_in.pos];
    if (is_ident_char(c)) {
      if (_in.pos == start && bits::is_ascii_digit(c)) return nullptr;
      ++_in.pos;
      continue;
    }
    const auto ext = read_extended_char(rest());
    if (!ext) break;
    // Absorb characters outside XID so that the whole run becomes one invalid token.
    const auto is_xid = (_in.pos == start) ? bts::is_xid_start : bts::is_xid_continue;
    if (!ext->code_point || !is_xid(*ext->code_point)) invalid = true;
    has_ucn |= ext->is_ucn;
    _in.pos += ext->length;
  }

  if (_in.pos == start) return nullptr;
  if (invalid) {
    return make_invalid(LexError::InvalidIdentifier, start, _in.pos);
  }
  Token *tok = make_token(lex::TokenCategory::Ident, start, _in.pos);
  tok->set_has_ucn(has_ucn);
  return tok;
}

Token *Lexer::try_read_punct() {
  // Amendment 1 (C94) added digraphs, and C99 is the first CStd that includes it.
  const auto match = match_punct(rest(), _ctx.options().std >= CStd::C99);
  if (!match) return nullptr;
  const std::size_t start = _in.pos;
  _in.pos += match->second;
  return make_punct(match->first, start, _in.pos);
}

Token *Lexer::try_read_literal() {
  for (const auto &[prefix, enc] : literal_prefixes) {
    if (!rest().starts_with(prefix)) continue;
    const std::size_t quote_pos = _in.pos + prefix.size();
    if (peek(prefix.size()) == '"') return read_string(_in.pos, quote_pos, enc);
    // C23 added u8 character literals.
    if (peek(prefix.size()) == '\'' && (enc != LiteralEncoding::Utf8 || _ctx.options().std >= CStd::C23))
      return read_char(_in.pos, quote_pos, enc);
  }
  return nullptr;
}

Token *Lexer::read_string(std::size_t start, std::size_t quote_pos, LiteralEncoding enc) {
  auto view = _in.text.substr(quote_pos + 1);
  const auto &layout = _ctx.layout();
  const u8 size = unit_size(enc, layout);
  const u64 unit_max = bits::mask(size);
  // Each source byte yields at most one code unit, and the literal ends by the end of the line.
  ArenaBuffer out(_ctx.arena(), view.find('\n') * size);

  // Encodes cp as UTF-8 for byte units, or as a UTF-16 surrogate pair if cp exceeds a 2-byte unit.
  // Returns false if cp does not fit.
  const auto put_code_point = [&](char32_t cp) {
    if (size == 1) return out.put_utf8(cp);
    if (size == 2 && cp > 0xFFFF && cp <= 0x10FFFF) {
      const u32 adj = static_cast<u32>(cp) - 0x10000;
      out.put(0xD800 + (adj >> 10), size, layout.byte_order);
      out.put(0xDC00 + (adj & 0x3FF), size, layout.byte_order);
      return true;
    }
    if (cp > unit_max) return false;
    out.put(static_cast<u32>(cp), size, layout.byte_order);
    return true;
  };

  bool valid = true;
  bool closed = false;
  while (!view.empty() && view.front() != '\n') {
    if (view.front() == '"') {
      closed = true;
      view.remove_prefix(1);
      break;
    }
    if (view.front() == '\\') {
      view.remove_prefix(1);
      const auto esc = read_escape(view);
      if (!esc) valid = false;
      else if (esc->is_ucn) valid &= put_code_point(esc->value);
      else if (esc->value > unit_max) valid = false;
      else out.put(esc->value, size, layout.byte_order);
    } else if (size == 1) {
      // Source bytes are already UTF-8.
      out.put_byte(view.front());
      view.remove_prefix(1);
    } else if (const auto dec = bts::decode_utf8(view)) {
      valid &= put_code_point(dec->code_point);
      view.remove_prefix(dec->length);
    } else {
      valid = false;
      view.remove_prefix(1);
    }
  }

  _in.pos = offset_of(view);
  if (!closed) return make_invalid(LexError::UnclosedString, start, _in.pos);
  if (!valid) return make_invalid(LexError::InvalidString, start, _in.pos);
  return make_string(enc, start, _in.pos, out.view());
}

Token *Lexer::read_char(std::size_t start, std::size_t quote_pos, LiteralEncoding enc) {
  auto view = _in.text.substr(quote_pos + 1);
  if (view.starts_with('\'') || view.starts_with('\n')) {
    if (view.starts_with('\'')) view.remove_prefix(1);
    _in.pos = offset_of(view);
    return make_invalid(LexError::EmptyChar, start, _in.pos);
  }

  const auto &layout = _ctx.layout();
  const bool plain = enc == LiteralEncoding::None;
  const bool bytes = plain || enc == LiteralEncoding::Utf8;
  // A plain literal packs characters into a target int. Other literals hold one code unit.
  const u8 width = plain ? layout.int_spec(IntKind::Int).size : unit_size(enc, layout);
  // Per C23 6.4.4.4, a u8 literal holds a source character only if it is one UTF-8 code unit.
  // Plain literals apply the same limit to source characters but accept universal character names up to 0xFF.
  const u64 escape_max = bytes ? 0xFF : bits::mask(width);
  const u64 ucn_max = plain ? 0xFF : (bytes ? 0x7F : escape_max);
  const u64 source_max = bytes ? 0x7F : escape_max;

  u64 value = 0;
  std::size_t count = 0;
  bool valid = true;
  bool closed = false;
  while (!view.empty() && view.front() != '\n') {
    if (view.front() == '\'') {
      closed = true;
      view.remove_prefix(1);
      break;
    }
    u64 ch = 0;
    if (view.front() == '\\') {
      view.remove_prefix(1);
      if (const auto esc = read_escape(view)) {
        ch = esc->value;
        if (ch > (esc->is_ucn ? ucn_max : escape_max)) valid = false;
      } else {
        valid = false;
      }
    } else if (const auto dec = bts::decode_utf8(view)) {
      ch = dec->code_point;
      if (ch > source_max) valid = false;
      view.remove_prefix(dec->length);
    } else {
      valid = false;
      view.remove_prefix(1);
    }
    value = plain ? (value << 8) | (ch & 0xFF) : ch;
    ++count;
  }

  _in.pos = offset_of(view);
  if (!closed) return make_invalid(LexError::UnclosedChar, start, _in.pos);
  // Only a plain literal may hold several characters, at most one per byte of int.
  if (!valid || count > (plain ? width : 1u)) return make_invalid(LexError::InvalidChar, start, _in.pos);
  // Sign-extend a single plain char so that 16-bit and 32-bit targets get the right int bit pattern.
  if (plain && count == 1 && layout.char_is_signed) value = bits::sign_extend(value, 1) & bits::mask(width);
  return make_char(enc, start, _in.pos, value);
}

bool IntLiteral::is_unsigned() const noexcept {
  if (const auto *bit_int = std::get_if<BitIntType>(&type)) return bit_int->is_unsigned;
  return !DataLayout::is_signed(std::get<IntKind>(type));
}

std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options) noexcept {
  using enum IntLiteralError;
  if (text.empty() || !bits::is_ascii_digit(text.front())) return std::unexpected(NotInteger);
  const bool allow_separators = options.std >= CStd::C23;
  const auto has_prefix = [&](char letter) {
    return text.size() >= 2 && text[0] == '0' && (text[1] == letter || text[1] == letter - 'a' + 'A');
  };

  // Accept 0b (C23) and 0o (C2y) in every standard, as slimcc does.
  u8 base = 10;
  if (has_prefix('x')) base = 16;
  else if (has_prefix('b')) base = 2;
  else if (has_prefix('o')) base = 8;
  if (base != 10) {
    text.remove_prefix(2);
  } else if (text.size() >= 2 && text[0] == '0' &&
             (bits::is_ascii_digit(text[1]) || (allow_separators && text[1] == '\''))) {
    // Leave the leading 0 in place so it counts as the first octal digit (e.g., 0'17).
    base = 8;
  }

  const bool hex = base == 16;
  if (text.find('.') != std::string_view::npos ||
      text.find_first_of(hex ? "pP" : "eE") != std::string_view::npos)
    return std::unexpected(NotInteger);

  u64 value = 0;
  bool has_digits = false;
  bool after_separator = false;
  while (!text.empty()) {
    if (allow_separators && text.front() == '\'') {
      if (!has_digits || after_separator) return std::unexpected(InvalidDigits);
      after_separator = true;
      text.remove_prefix(1);
      continue;
    }
    const auto digit = bits::from_hex(text.front());
    if (!digit || *digit >= base) break;
    if (value > (std::numeric_limits<u64>::max() - *digit) / base) return std::unexpected(TooLarge);
    value = value * base + *digit;
    has_digits = true;
    after_separator = false;
    text.remove_prefix(1);
  }
  if (!has_digits || after_separator || (!text.empty() && bits::is_ascii_digit(text.front())))
    return std::unexpected(InvalidDigits);

  // C23 6.4.4.1 allows u before or after one of l, ll, or wb.
  bool is_unsigned = false;
  std::size_t longs = 0;
  bool bit_precise = false;
  const auto take_unsigned = [&] {
    if (is_unsigned || !(text.starts_with('u') || text.starts_with('U'))) return;
    is_unsigned = true;
    text.remove_prefix(1);
  };
  take_unsigned();
  if (text.starts_with("ll") || text.starts_with("LL")) longs = 2;
  else if (text.starts_with('l') || text.starts_with('L')) longs = 1;
  else if (text.starts_with("wb") || text.starts_with("WB")) bit_precise = true;
  text.remove_prefix(bit_precise ? 2 : longs);
  take_unsigned();
  if (!text.empty()) return std::unexpected(InvalidSuffix);

  if (bit_precise) {
    // Use the narrowest width that holds the value, plus a sign bit for wb. A signed _BitInt needs at least 2 bits.
    const auto magnitude = static_cast<u16>(std::bit_width(value));
    const u16 width = is_unsigned ? std::max<u16>(magnitude, 1) : std::max<u16>(magnitude + 1, 2);
    return IntLiteral{value, BitIntType{width, is_unsigned}};
  }

  // Candidates follow C23 6.4.4.1, and C89 also tries unsigned long for a decimal.
  // If no signed type fits a decimal, slimcc and GCC fall back to unsigned long long.
  constexpr IntKind unsigned_order[] = {IntKind::UInt, IntKind::ULong, IntKind::ULLong};
  constexpr IntKind decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::LLong, IntKind::ULLong};
  constexpr IntKind c89_decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::ULong, IntKind::LLong,
                                           IntKind::ULLong};
  constexpr IntKind radix_order[] = {IntKind::Int,   IntKind::UInt,  IntKind::Long,
                                     IntKind::ULong, IntKind::LLong, IntKind::ULLong};

  std::span<const IntKind> candidates;
  if (is_unsigned) candidates = std::span(unsigned_order).subspan(longs);
  else if (base != 10) candidates = std::span(radix_order).subspan(longs * 2);
  else if (options.std == CStd::C89 && longs < 2) candidates = std::span(c89_decimal_order).subspan(longs);
  else candidates = std::span(decimal_order).subspan(longs);

  for (IntKind kind : candidates) {
    const u8 bytes = layout.int_spec(kind).size;
    const u64 limit = DataLayout::is_signed(kind) ? bits::max_signed(bytes) : bits::mask(bytes);
    if (value <= limit) return IntLiteral{value, kind};
  }
  return std::unexpected(TooLarge);
}

std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok) {
  if (!tok.has_ucn()) return tok.text;
  // A universal character name spans at least 5 bytes and encodes to at most 4, so tok.text.size() bounds the output.
  ArenaBuffer out(arena, tok.text.size());
  auto view = tok.text;
  while (!view.empty()) {
    if (view.starts_with("\\u") || view.starts_with("\\U")) {
      auto probe = view.substr(1);
      if (const auto ucn = read_ucn(probe)) {
        out.put_utf8(*ucn);
        view = probe;
        continue;
      }
    }
    out.put_byte(view.front());
    view.remove_prefix(1);
  }
  return out.view();
}

} // namespace pepp::tc::c
