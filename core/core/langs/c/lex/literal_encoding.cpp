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

#include "core/langs/c/lex/literal_encoding.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/unicode/utf16.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/langs/c/lex/escape.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

// The packing rules for one character constant encoding.
struct CharRules {
  // Largest value of a numeric escape, and of a source character or universal character name.
  u64 escape_max, character_max;
  // Size in bytes of the constant's value.
  u8 width;
  // True for one byte per character, the first most significant, as in GCC (C23 6.4.4.4p11).
  bool packs;
};

CharRules char_rules(LiteralEncoding enc, const DataLayout &layout) noexcept {
  // As in Clang, a u8 or plain constant rejects a character of two or more UTF-8 code units (C23 6.4.4.4p9, p11).
  if (enc == LiteralEncoding::None) return {0xFF, 0x7F, layout.int_spec(IntKind::Int).size, true};
  else if (enc == LiteralEncoding::Utf8) return {0xFF, 0x7F, code_unit_size(enc, layout), false};
  const auto width = code_unit_size(enc, layout);
  const auto max = bits::mask(width);
  return {max, max, width, false};
}

// The value accumulated from a character constant body.
struct CharValue {
  u64 value = 0;
  std::size_t count = 0;
  // The error of the first invalid character.
  std::optional<LexError> error;
};

// Returns why the element cannot be part of a constant under the rules, or nullopt.
std::optional<LexError> element_error(const LiteralElement &element, const CharRules &rules) noexcept {
  using K = LiteralElement::Kind;
  switch (element.kind) {
  case K::BadSource: [[fallthrough]];
  case K::BadEscape: return LexError::InvalidChar;
  case K::UnknownEscape: return LexError::UnknownEscape;
  case K::Escape:
    if (element.value > rules.escape_max) return LexError::InvalidChar;
    else return std::nullopt;
  case K::Ucn: [[fallthrough]];
  case K::Source:
    if (element.value > rules.character_max) return LexError::CharTooLarge;
    else return std::nullopt;
  }
  return std::nullopt;
}

// Consume elements up to the closing quote, newline, or EOF.
CharValue read_char_body(std::string_view &body, const CharRules &rules) noexcept {
  CharValue out;
  while (const auto element = read_source_element(body, '\'')) {
    if (!out.error) out.error = element_error(*element, rules);
    out.value = rules.packs ? (out.value << 8) | (element->value & 0xFF) : element->value;
    ++out.count;
  }
  return out;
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
  } else if (size == 2) {
    std::array<char16_t, 2> utf16;
    const auto count = bts::encode_utf16(code_point, utf16);
    if (count == 0) return std::nullopt;
    CodeUnits ret{.count = static_cast<u8>(count)};
    std::ranges::copy(std::span(utf16).first(count), ret.units.begin());
    return ret;
  } else if (code_point > bits::mask(size)) return std::nullopt;
  else return CodeUnits{{code_point}, 1};
}

// One-byte encodings preserve malformed source bytes.
std::optional<CodeUnits> encode_element(const LiteralElement &element, u8 size) noexcept {
  using K = LiteralElement::Kind;
  const bool is_source = element.kind == K::Source || element.kind == K::BadSource;
  if (size == 1 && is_source) {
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
  case K::BadEscape: [[fallthrough]];
  case K::UnknownEscape: break;
  }
  return std::nullopt;
}

// Write a code unit at the front of a buffer in the target's byte order, then advance the buffer past it.
void store_unit(std::span<u8> &out, u32 unit, u8 size, bits::Order order) {
  if (out.size() < size) throw std::logic_error("String literal needs more bytes than measured");
  if (size == 1) out.front() = static_cast<u8>(unit);
  else if (size <= sizeof(unit)) bits::memcpy_endian(out.first(size), order, unit);
  else bits::memcpy_endian(out.first(size), order, static_cast<u64>(unit));
  out = out.subspan(size);
}

// Read the text of a string literal through its closing quote, consuming it. Returns the size of its decoded code
// units in bytes.
std::expected<std::size_t, LexError> measure_string(std::string_view &body, u8 size) {
  std::size_t bytes = 0;
  std::optional<LexError> error;
  while (const auto element = read_source_element(body, '"')) {
    if (const auto encoded = encode_element(*element, size)) bytes += encoded->count * size;
    else if (!error)
      error = element->kind == LiteralElement::Kind::UnknownEscape ? LexError::UnknownEscape : LexError::InvalidString;
  }
  if (!take_closing_quote(body, '"')) return std::unexpected(LexError::UnterminatedString);
  if (error) return std::unexpected(*error);
  return bytes;
}

// Write the code units of a string body already accepted by the measuring pass.
void decode_string(std::string_view body, u8 size, bits::Order order, std::span<u8> out) {
  while (const auto element = read_source_element(body, '"')) {
    const auto encoded = encode_element(*element, size);
    if (!encoded) throw std::logic_error("String literal element failed to encode after measurement");
    for (const u32 unit : encoded->view()) store_unit(out, unit, size, order);
  }
  if (!out.empty()) throw std::logic_error("String literal wrote fewer bytes than measured");
}

} // namespace

u8 code_unit_size(LiteralEncoding enc, const DataLayout &layout) noexcept {
  switch (enc) {
  case LiteralEncoding::None:
  case LiteralEncoding::Utf8: return 1;
  case LiteralEncoding::Utf16: return 2;
  case LiteralEncoding::Utf32: return 4;
  case LiteralEncoding::Wide: return layout.int_spec(layout.wchar_type).size;
  }
  return 1;
}

std::expected<u64, LexError> read_char_value(std::string_view &body, LiteralEncoding enc,
                                            const DataLayout &layout) noexcept {
  if (body.starts_with('\n')) return std::unexpected(LexError::EmptyChar);

  const auto rules = char_rules(enc, layout);
  const auto chars = read_char_body(body, rules);
  if (!take_closing_quote(body, '\'')) return std::unexpected(LexError::UnterminatedChar);

  if (chars.count == 0) return std::unexpected(LexError::EmptyChar);
  else if (chars.error) return std::unexpected(*chars.error);
  else if (chars.count > (rules.packs ? rules.width : 1u)) return std::unexpected(LexError::InvalidChar);
  return chars.value;
}

std::expected<std::string_view, LexError> read_string_value(std::string_view &body, LiteralEncoding enc,
                                                          const DataLayout &layout, bts::ObjectArena &arena) {
  const auto text = body;
  const u8 size = code_unit_size(enc, layout);
  const auto bytes = measure_string(body, size);
  if (!bytes) return std::unexpected(bytes.error());
  if (*bytes == 0) return std::string_view{};

  auto *decoded = static_cast<u8 *>(arena.allocate(*bytes, 1));
  decode_string(text, size, layout.byte_order, {decoded, *bytes});
  return bits::as_string_view({decoded, *bytes});
}

} // namespace pepp::tc::c
