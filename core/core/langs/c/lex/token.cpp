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

#include "core/langs/c/lex/token.hpp"
#include <algorithm>
#include "core/langs/c/lex/keywords.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

// One spelling of a punctuator. to_string skips digraphs.
struct PunctSpelling {
  std::string_view text;
  Punct punct;
  bool is_digraph = false;
};

// A longer spelling precedes any shorter prefix of it, so the first match is the longest.
constexpr PunctSpelling punct_text[] = {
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

// Returns the keyword of an entry, or nullopt if the options do not reserve its spelling.
std::optional<Keyword> reserved_keyword(const KeywordEntry &entry, const CompileOptions &options) noexcept {
  if ((entry.min_std && options.std >= *entry.min_std) || (entry.gnu_reserved && options.gnu_keywords))
    return entry.kind;
  return std::nullopt;
}

} // namespace

std::string_view to_string(Punct kind) noexcept {
  if (kind == Punct::Other) return {};
  for (const auto &spelling : punct_text)
    if (spelling.punct == kind && !spelling.is_digraph) return spelling.text;
  return {};
}

std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool digraphs) noexcept {
  for (const auto &spelling : punct_text) {
    if (spelling.is_digraph && !digraphs) continue;
    if (text.starts_with(spelling.text)) return {{spelling.punct, spelling.text.size()}};
  }
  return std::nullopt;
}

std::string_view to_string(LexError error) noexcept {
  switch (error) {
  case LexError::StrayCharacter: return "stray character in program";
  case LexError::InvalidIdentifier: return "invalid character in identifier";
  case LexError::UnclosedString: return "unclosed string literal";
  case LexError::InvalidString: return "invalid escape or character in string literal";
  case LexError::EmptyChar: return "empty character literal";
  case LexError::UnclosedChar: return "unclosed character literal";
  case LexError::InvalidChar: return "invalid character literal";
  }
  return {};
}

std::string token_repr(const Token &tok) {
  using lex::TokenCategory;
  switch (tok.category) {
  case TokenCategory::Eof: return "EoF()";
  case TokenCategory::Ident: return fmt::format("Ident({})", tok.text);
  case lex::category_of(CCategory::Keyword): return fmt::format("Keyword({})", tok.text);
  case TokenCategory::Punct: return fmt::format("Punct({})", tok.text);
  case lex::category_of(CCategory::Float): return fmt::format("Float({})", tok.text);
  case lex::category_of(CCategory::PPNum): return fmt::format("PPNum({})", tok.text);
  case TokenCategory::String: return fmt::format("String({})", tok.text);
  case TokenCategory::Char: return fmt::format("Char({})", tok.text);
  default: return fmt::format("Invalid({})", tok.text);
  }
}

std::optional<Keyword> classify_keyword(std::string_view text, const CompileOptions &options) noexcept {
  const auto it = std::ranges::lower_bound(keywords, text, {}, &KeywordEntry::text);
  if (it == std::end(keywords) || it->text != text) return std::nullopt;
  return reserved_keyword(*it, options);
}

std::optional<Keyword> classify_keyword(const IdentTable &idents, u32 id, const CompileOptions &options) noexcept {
  const auto index = idents.keyword_index(id);
  return index ? reserved_keyword(keywords[*index], options) : std::nullopt;
}

bool is_type_keyword(Keyword kind) noexcept { return kind >= Keyword::Void && kind <= Keyword::AutoType; }

} // namespace pepp::tc::c
