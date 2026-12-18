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

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include "core/compile/lex/token_header.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

// A token category specific to C.
enum class CCategory : u8 {
  Keyword = static_cast<u8>(lex::TokenCategory::FirstUser),
  Float,
  PPNum,
  // decoded_str views the bytes of an #embed resource, which the context's SourceFileTable owns. The token stands for
  // their comma-separated values (C23 6.10.3.1p7).
  Embed,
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

enum class CTokenFlag : u8 {
  // Suppress expansion after reading the name of an active macro.
  DontExpand = static_cast<u8>(lex::TokenFlag::FirstUser),
  // The preprocessor reported an error and kept the token for recovery.
  Diagnosed = static_cast<u8>(lex::TokenFlag::FirstUser) << 1,
  // The preprocessor kept the token as part of a #pragma directive, and the parser skips it.
  Pragma = static_cast<u8>(lex::TokenFlag::FirstUser) << 2,
};

// Returns the non-digraph text of a punctuator, or an empty view for Punct::Other.
std::string_view to_string(Punct kind) noexcept;
// Return the longest matching punctuator and its length. Consider digraphs only when requested.
std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool digraphs) noexcept;

bool is_type_keyword(Keyword kind) noexcept;

} // namespace pepp::tc::c
