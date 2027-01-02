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

#include "core/langs/c/lex/token_enum.hpp"

namespace pepp::tc::c {
namespace {

struct Digraph {
  std::string_view text;
  Punct punct;
};

// %:%: must precede its prefix %:.
constexpr Digraph digraphs[] = {
    {"%:%:", Punct::Hash2}, {"<:", Punct::LBrack}, {":>", Punct::RBrack},
    {"<%", Punct::LBrace},  {"%>", Punct::RBrace}, {"%:", Punct::Hash},
};

// A longer entry precedes any prefix of it, so the first match is the longest.
constexpr Punct puncts[] = {
    Punct::LAngle2Eq, Punct::RAngle2Eq, Punct::Dot3,      Punct::Arrow,  Punct::Plus2,   Punct::Minus2, Punct::LAngle2,
    Punct::RAngle2,   Punct::LAngleEq,  Punct::RAngleEq,  Punct::Eq2,    Punct::BangEq,  Punct::Amp2,   Punct::Pipe2,
    Punct::StarEq,    Punct::SlashEq,   Punct::PercentEq, Punct::PlusEq, Punct::MinusEq, Punct::AmpEq,  Punct::CaretEq,
    Punct::PipeEq,    Punct::Hash2,     Punct::Colon2,    Punct::LParen, Punct::RParen,  Punct::Comma,  Punct::Semi,
    Punct::QMark,     Punct::LBrack,    Punct::RBrack,    Punct::LBrace, Punct::RBrace,  Punct::BitNot, Punct::LAngle,
    Punct::RAngle,    Punct::Bang,      Punct::Percent,   Punct::Star,   Punct::Slash,   Punct::Caret,  Punct::Hash,
    Punct::Dot,       Punct::Colon,     Punct::Amp,       Punct::Plus,   Punct::Minus,   Punct::Pipe,   Punct::Eq,
};

} // namespace

std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool allow_digraphs) noexcept {
  // Test digraphs first, since each one is longer than a punctuator prefixing it (e.g., <: and <).
  if (allow_digraphs)
    for (const auto &[digraph, punct] : digraphs)
      if (text.starts_with(digraph)) return {{punct, digraph.size()}};
  if (const auto punct = lex::match_punct(text, puncts)) return {{*punct, to_string(*punct).size()}};
  return std::nullopt;
}

bool is_type_keyword(Keyword kind) noexcept { return kind >= Keyword::Void && kind <= Keyword::AutoType; }

bool is_variadic_builtin(Keyword kind) noexcept {
  return kind == Keyword::VaStart || kind == Keyword::VaArg || kind == Keyword::VaEnd || kind == Keyword::VaCopy;
}

} // namespace pepp::tc::c
