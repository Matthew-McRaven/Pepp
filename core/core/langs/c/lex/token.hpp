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
#pragma once

#include <string>
#include <string_view>
#include <type_traits>
#include "core/compile/lex/token_header.hpp"
#include "core/integers.h"
#include "core/langs/c/expansion_table.hpp"
#include "core/langs/c/ident_table.hpp"
#include "core/langs/c/lex/lexer_error.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/reserved_ident.hpp"

namespace pepp::tc::c {

// A token that extends TokenHeader with macro metadata.
struct Token : lex::TokenHeader {
  // The innermost macro expansion containing the token, or an invalid ID for tokens read from source.
  ExpansionID expansion;
  // Decoded string literal bytes in target endianness, excluding the trailing NUL.
  std::string_view decoded_str;

  constexpr bool is_keyword(Keyword k) const noexcept {
    return is_category(CCategory::Keyword) && subcategory<Keyword>() == k;
  }
  constexpr bool is_ident(IdentID id) const noexcept {
    return category == lex::TokenCategory::Ident && ident_id() == id;
  }
  constexpr bool is_ident(ReservedIdent ident) const noexcept { return is_ident(id_of(ident)); }
  // Only a line-start # read from a file can begin a directive.
  constexpr bool starts_directive() const noexcept { return at_bol() && is_punct(Punct::Hash); }
  constexpr Punct punct() const noexcept { return subcategory<Punct>(); }
  constexpr Keyword keyword() const noexcept { return subcategory<Keyword>(); }
  constexpr LiteralEncoding encoding() const noexcept { return subcategory<LiteralEncoding>(); }
  constexpr LexError lex_error() const noexcept { return subcategory<LexError>(); }
  // Returns the IdentTable ID of an identifier. Meaningless for other tokens.
  constexpr IdentID ident_id() const noexcept { return IdentID{static_cast<u32>(value)}; }
  constexpr bool dont_expand() const noexcept { return has_flag(CTokenFlag::DontExpand); }
  constexpr void set_dont_expand(bool on = true) noexcept { set_flag(CTokenFlag::DontExpand, on); }
  constexpr bool has_ucn() const noexcept { return has_flag(CTokenFlag::HasUcn); }
  constexpr void set_has_ucn(bool on = true) noexcept { set_flag(CTokenFlag::HasUcn, on); }
};

static_assert(std::is_trivially_destructible_v<Token>);

// Formats tok as Category(text) for diagnostics and tests.
std::string token_repr(const Token &tok);

} // namespace pepp::tc::c
