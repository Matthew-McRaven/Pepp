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
#include <cstddef>
#include "core/langs/c/lex/escape.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {
namespace {

// The packing rules for one character constant encoding.
struct CharRules {
  // Largest value of each kind of character.
  u64 escape_max, ucn_max, source_max;
  // Size in bytes of the constant's value.
  u8 width;
  // True when the value packs one byte per character.
  bool packs;

  u64 max_of(LiteralElement::Kind kind) const noexcept {
    switch (kind) {
    case LiteralElement::Kind::Escape: return escape_max;
    case LiteralElement::Kind::Ucn: return ucn_max;
    case LiteralElement::Kind::Source: return source_max;
    case LiteralElement::Kind::BadSource:
    case LiteralElement::Kind::BadEscape: break;
    }
    return 0;
  }
};

CharRules char_rules(LiteralEncoding enc, const DataLayout &layout) noexcept {
  const bool plain = enc == LiteralEncoding::None;
  const bool bytes = plain || enc == LiteralEncoding::Utf8;
  const u8 width = plain ? layout.int_spec(IntKind::Int).size : code_unit_size(enc, layout);
  // Per C23 6.4.4.4, a u8 literal holds a source character only if it is one UTF-8 code unit.
  // Plain literals apply the same limit to source characters but accept universal character names up to 0xFF.
  const u64 escape_max = bytes ? 0xFF : bits::mask(width);
  return {escape_max, plain ? 0xFF : (bytes ? 0x7F : escape_max), bytes ? 0x7F : escape_max, width, plain};
}

// The value accumulated from a character constant body.
struct CharValue {
  u64 value = 0;
  std::size_t count = 0;
  bool valid = true;
};

// Consume elements up to the closing quote, newline, or EOF.
CharValue read_char_body(std::string_view &body, const CharRules &rules) noexcept {
  CharValue out;
  while (const auto element = read_source_element(body, '\'')) {
    const auto kind = element->kind;
    const bool malformed = kind == LiteralElement::Kind::BadSource || kind == LiteralElement::Kind::BadEscape;
    const u64 value = malformed ? 0 : element->value;
    if (malformed || value > rules.max_of(kind)) out.valid = false;
    out.value = rules.packs ? (out.value << 8) | (value & 0xFF) : value;
    ++out.count;
  }
  return out;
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
  if (!body.starts_with('\'')) return std::unexpected(LexError::UnclosedChar);
  body.remove_prefix(1);

  if (chars.count == 0) return std::unexpected(LexError::EmptyChar);
  if (!chars.valid || chars.count > (rules.packs ? rules.width : 1u))
    return std::unexpected(LexError::InvalidChar);
  // A signed plain char extends to the target int width before the caller uses its bit pattern.
  if (rules.packs && chars.count == 1 && layout.char_is_signed)
    return bits::sign_extend(chars.value, 1) & bits::mask(rules.width);
  return chars.value;
}

} // namespace pepp::tc::c
