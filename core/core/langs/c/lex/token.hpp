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

#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include "core/compile/lex/token_header.hpp"
#include "core/integers.h"
#include "core/langs/c/context.hpp"
#include "core/langs/c/expansion_table.hpp"
#include "core/langs/c/reserved_ident.hpp"

namespace pepp::tc::c {

// The kinds of token specific to C.
enum class CCategory : u8 {
  Keyword = static_cast<u8>(lex::TokenCategory::FirstUser),
  Float,
  PPNum,
};

enum class Punct : u16 {
  Other,
  LParen,
  RParen,
  Comma,
  Semi,
  QMark,
  LBrack,
  RBrack,
  LCurly,
  RCurly,
  BitNot,
  LAngle,
  LAngleEq,
  LAngle2,
  RAngle,
  RAngleEq,
  RAngle2,
  Bang,
  BangEq,
  Percent,
  Star,
  Slash,
  Caret,
  Eq2,
  Hash,
  Hash2,
  Dot,
  Dot3,
  Colon,
  Colon2,
  Amp,
  Amp2,
  Plus,
  Plus2,
  Minus,
  Minus2,
  Pipe,
  Pipe2,
  Arrow,
  Eq,
  PlusEq,
  MinusEq,
  StarEq,
  SlashEq,
  PercentEq,
  AmpEq,
  PipeEq,
  CaretEq,
  LAngle2Eq,
  RAngle2Eq,
};

enum class Keyword : u16 {
  Return,
  If,
  Else,
  For,
  While,
  Do,
  Goto,
  Break,
  Continue,
  Switch,
  Case,
  Default,
  Sizeof,
  Generic,
  Countof,
  Alignof,
  Asm,
  StaticAssert,
  True,
  False,
  Nullptr,
  Defer,
  Func,
  Label,

  // Keep Void through AutoType contiguous, since is_type_keyword tests the range.
  Void,
  Char,
  Short,
  Int,
  Long,
  Float,
  Double,
  Unsigned,
  Struct,
  Union,
  Enum,
  Typedef,
  Static,
  Extern,
  Auto,
  Register,
  Atomic,
  Noreturn,
  BitInt,
  Alignas,
  Bool,
  Const,
  Constexpr,
  Inline,
  Restrict,
  Signed,
  Typeof,
  TypeofUnqual,
  ThreadLocal,
  Volatile,
  AutoType,
};

enum class LiteralEncoding : u8 {
  None,
  Utf8,
  Utf16,
  Utf32,
  Wide,
};

// Why the lexer marked a token TokenCategory::Invalid.
enum class LexError : u16 {
  StrayCharacter,
  InvalidIdentifier,
  UnclosedString,
  InvalidString,
  EmptyChar,
  UnclosedChar,
  InvalidChar,
};

enum class CTokenFlag : u8 {
  // Prevents re-expanding a macro name while that macro is active.
  DontExpand = static_cast<u8>(lex::TokenFlag::FirstUser),
  HasUcn = DontExpand << 1,
};

// A token that extends TokenHeader with macro metadata.
struct Token : lex::TokenHeader {
  // Original token before macro expansion, or nullptr for unexpanded tokens.
  const Token *origin = nullptr;
  // The innermost macro expansion containing the token, or an invalid ID for tokens read from source.
  ExpansionID expansion;
  // 1-based physical line of the token's first character.
  u32 line = 0;
  // Decoded string literal bytes in target endianness, excluding the trailing NUL.
  std::string_view decoded_str;

  constexpr bool is_keyword(Keyword k) const noexcept {
    return is_category(CCategory::Keyword) && subcategory<Keyword>() == k;
  }
  constexpr bool is_ident(u32 id) const noexcept { return category == lex::TokenCategory::Ident && ident_id() == id; }
  constexpr bool is_ident(ReservedIdent ident) const noexcept { return is_ident(id_of(ident)); }
  // Only a line-start # read from a file can begin a directive.
  constexpr bool starts_directive() const noexcept { return at_bol() && is_punct(Punct::Hash); }
  constexpr Punct punct() const noexcept { return subcategory<Punct>(); }
  constexpr Keyword keyword() const noexcept { return subcategory<Keyword>(); }
  constexpr LiteralEncoding encoding() const noexcept { return subcategory<LiteralEncoding>(); }
  constexpr LexError lex_error() const noexcept { return subcategory<LexError>(); }
  // Returns the IdentTable ID of an identifier. Meaningless for other tokens.
  constexpr u32 ident_id() const noexcept { return static_cast<u32>(value); }
  constexpr bool dont_expand() const noexcept { return has_flag(CTokenFlag::DontExpand); }
  constexpr void set_dont_expand(bool on = true) noexcept { set_flag(CTokenFlag::DontExpand, on); }
  constexpr bool has_ucn() const noexcept { return has_flag(CTokenFlag::HasUcn); }
  constexpr void set_has_ucn(bool on = true) noexcept { set_flag(CTokenFlag::HasUcn, on); }
};

static_assert(std::is_trivially_destructible_v<Token>);

// Returns the non-digraph text of a punctuator, or an empty view for Punct::Other.
std::string_view to_string(Punct kind) noexcept;
// Returns the longest punctuator that starts text and its length, or nullopt. Includes digraphs only when requested.
std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool digraphs) noexcept;

// Returns the diagnostic message for error.
std::string_view to_string(LexError error) noexcept;

// Formats tok as Category(text) for diagnostics and tests.
std::string token_repr(const Token &tok);

// Maps an identifier to a Keyword, or nullopt if it is not a keyword.
std::optional<Keyword> classify_keyword(std::string_view text, const CompileOptions &options) noexcept;
// Maps an identifier ID to a Keyword, or returns nullopt if the ID is not a keyword.
std::optional<Keyword> classify_keyword(const IdentTable &idents, u32 id, const CompileOptions &options) noexcept;

bool is_type_keyword(Keyword kind) noexcept;

} // namespace pepp::tc::c
