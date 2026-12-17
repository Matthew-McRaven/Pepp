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

// One textual variant of a given punctuator. e.g., %:%: and ## are the same because of di-graphs.
struct PunctText {
  std::string_view text;
  Punct punct;
  bool is_digraph = false;
};

// A longer entry precedes any shorter prefix of it, so the first match is the longest.
constexpr PunctText punct_text[] = {
    {"%:%:", Punct::Hash2, true},
    {"<<=", Punct::LAngle2Eq},
    {">>=", Punct::RAngle2Eq},
    {"...", Punct::Dot3},
    {"<:", Punct::LBrack, true},
    {":>", Punct::RBrack, true},
    {"<%", Punct::LCurly, true},
    {"%>", Punct::RCurly, true},
    {"%:", Punct::Hash, true},
    {"->", Punct::Arrow},
    {"++", Punct::Plus2},
    {"--", Punct::Minus2},
    {"<<", Punct::LAngle2},
    {">>", Punct::RAngle2},
    {"<=", Punct::LAngleEq},
    {">=", Punct::RAngleEq},
    {"==", Punct::Eq2},
    {"!=", Punct::BangEq},
    {"&&", Punct::Amp2},
    {"||", Punct::Pipe2},
    {"*=", Punct::StarEq},
    {"/=", Punct::SlashEq},
    {"%=", Punct::PercentEq},
    {"+=", Punct::PlusEq},
    {"-=", Punct::MinusEq},
    {"&=", Punct::AmpEq},
    {"^=", Punct::CaretEq},
    {"|=", Punct::PipeEq},
    {"##", Punct::Hash2},
    {"::", Punct::Colon2},
    {"(", Punct::LParen},
    {")", Punct::RParen},
    {",", Punct::Comma},
    {";", Punct::Semi},
    {"?", Punct::QMark},
    {"[", Punct::LBrack},
    {"]", Punct::RBrack},
    {"{", Punct::LCurly},
    {"}", Punct::RCurly},
    {"~", Punct::BitNot},
    {"<", Punct::LAngle},
    {">", Punct::RAngle},
    {"!", Punct::Bang},
    {"%", Punct::Percent},
    {"*", Punct::Star},
    {"/", Punct::Slash},
    {"^", Punct::Caret},
    {"#", Punct::Hash},
    {".", Punct::Dot},
    {":", Punct::Colon},
    {"&", Punct::Amp},
    {"+", Punct::Plus},
    {"-", Punct::Minus},
    {"|", Punct::Pipe},
    {"=", Punct::Eq},
    {"@", Punct::Other},
    {"`", Punct::Other},
    {"\\", Punct::Other},
};

} // namespace

std::string_view to_string(Punct kind) noexcept {
  if (kind == Punct::Other) return {};
  for (const auto &entry : punct_text)
    if (entry.punct == kind && !entry.is_digraph) return entry.text;
  return {};
}

std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool digraphs) noexcept {
  for (const auto &entry : punct_text) {
    if (entry.is_digraph && !digraphs) continue;
    if (text.starts_with(entry.text)) return {{entry.punct, entry.text.size()}};
  }
  return std::nullopt;
}

// 'else' starts no statement (C23 6.8.4p1).
bool is_statement_keyword(Keyword kind) noexcept {
  return kind >= Keyword::Return && kind <= Keyword::Default && kind != Keyword::Else;
}

bool is_type_keyword(Keyword kind) noexcept { return kind >= Keyword::Void && kind <= Keyword::AutoType; }

} // namespace pepp::tc::c
