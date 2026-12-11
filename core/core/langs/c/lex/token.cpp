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
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

// A keyword spelling and the modes reserving it.
struct KeywordEntry {
  std::string_view text;
  Keyword kind;
  // The earliest standard reserving the spelling, or nullopt if only options.gnu_keywords reserves it.
  std::optional<CStd> min_std;
  // Reserves the spelling in every standard when options.gnu_keywords is set.
  bool gnu_reserved = false;
};

// Sorted by byte order for std::ranges::lower_bound.
constexpr KeywordEntry keywords[] = {
    {"_Alignas", Keyword::Alignas, CStd::C89},
    {"_Alignof", Keyword::Alignof, CStd::C89},
    {"_Atomic", Keyword::Atomic, CStd::C89},
    {"_BitInt", Keyword::BitInt, CStd::C89},
    {"_Bool", Keyword::Bool, CStd::C89},
    {"_Countof", Keyword::Countof, CStd::C89},
    {"_Defer", Keyword::Defer, CStd::C89},
    {"_Generic", Keyword::Generic, CStd::C89},
    {"_Noreturn", Keyword::Noreturn, CStd::C89},
    {"_Static_assert", Keyword::StaticAssert, CStd::C89},
    {"_Thread_local", Keyword::ThreadLocal, CStd::C89},
    {"__FUNCTION__", Keyword::Func, CStd::C89},
    {"__alignof", Keyword::Alignof, CStd::C89},
    {"__alignof__", Keyword::Alignof, CStd::C89},
    {"__asm", Keyword::Asm, CStd::C89},
    {"__asm__", Keyword::Asm, CStd::C89},
    {"__auto_type", Keyword::AutoType, CStd::C89},
    {"__const", Keyword::Const, CStd::C89},
    {"__const__", Keyword::Const, CStd::C89},
    {"__func__", Keyword::Func, CStd::C89},
    {"__inline", Keyword::Inline, CStd::C89},
    {"__inline__", Keyword::Inline, CStd::C89},
    {"__label__", Keyword::Label, CStd::C89},
    {"__restrict", Keyword::Restrict, CStd::C89},
    {"__restrict__", Keyword::Restrict, CStd::C89},
    {"__signed", Keyword::Signed, CStd::C89},
    {"__signed__", Keyword::Signed, CStd::C89},
    {"__thread", Keyword::ThreadLocal, CStd::C89},
    {"__typeof", Keyword::Typeof, CStd::C89},
    {"__typeof__", Keyword::Typeof, CStd::C89},
    {"__typeof_unqual", Keyword::TypeofUnqual, CStd::C89},
    {"__typeof_unqual__", Keyword::TypeofUnqual, CStd::C89},
    {"__volatile", Keyword::Volatile, CStd::C89},
    {"__volatile__", Keyword::Volatile, CStd::C89},
    {"alignas", Keyword::Alignas, CStd::C23},
    {"alignof", Keyword::Alignof, CStd::C23},
    {"asm", Keyword::Asm, std::nullopt, true},
    {"auto", Keyword::Auto, CStd::C89},
    {"bool", Keyword::Bool, CStd::C23},
    {"break", Keyword::Break, CStd::C89},
    {"case", Keyword::Case, CStd::C89},
    {"char", Keyword::Char, CStd::C89},
    {"const", Keyword::Const, CStd::C89},
    {"constexpr", Keyword::Constexpr, CStd::C23},
    {"continue", Keyword::Continue, CStd::C89},
    {"default", Keyword::Default, CStd::C89},
    {"do", Keyword::Do, CStd::C89},
    {"double", Keyword::Double, CStd::C89},
    {"else", Keyword::Else, CStd::C89},
    {"enum", Keyword::Enum, CStd::C89},
    {"extern", Keyword::Extern, CStd::C89},
    {"false", Keyword::False, CStd::C23},
    {"float", Keyword::Float, CStd::C89},
    {"for", Keyword::For, CStd::C89},
    {"goto", Keyword::Goto, CStd::C89},
    {"if", Keyword::If, CStd::C89},
    {"inline", Keyword::Inline, CStd::C99, true},
    {"int", Keyword::Int, CStd::C89},
    {"long", Keyword::Long, CStd::C89},
    {"nullptr", Keyword::Nullptr, CStd::C23},
    {"register", Keyword::Register, CStd::C89},
    {"restrict", Keyword::Restrict, CStd::C99},
    {"return", Keyword::Return, CStd::C89},
    {"short", Keyword::Short, CStd::C89},
    {"signed", Keyword::Signed, CStd::C89},
    {"sizeof", Keyword::Sizeof, CStd::C89},
    {"static", Keyword::Static, CStd::C89},
    {"static_assert", Keyword::StaticAssert, CStd::C23},
    {"struct", Keyword::Struct, CStd::C89},
    {"switch", Keyword::Switch, CStd::C89},
    {"thread_local", Keyword::ThreadLocal, CStd::C23},
    {"true", Keyword::True, CStd::C23},
    {"typedef", Keyword::Typedef, CStd::C89},
    {"typeof", Keyword::Typeof, CStd::C23, true},
    {"typeof_unqual", Keyword::TypeofUnqual, CStd::C23},
    {"union", Keyword::Union, CStd::C89},
    {"unsigned", Keyword::Unsigned, CStd::C89},
    {"void", Keyword::Void, CStd::C89},
    {"volatile", Keyword::Volatile, CStd::C89},
    {"while", Keyword::While, CStd::C89},
};
static_assert(std::ranges::is_sorted(keywords, {}, &KeywordEntry::text));

// One spelling of a punctuator. to_string skips digraphs.
struct PunctSpelling {
  std::string_view text;
  Punct punct;
  bool is_digraph = false;
};

// A longer spelling precedes any shorter prefix of it, so the first match is the longest.
constexpr PunctSpelling punct_spellings[] = {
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
  for (const auto &spelling : punct_spellings)
    if (spelling.punct == kind && !spelling.is_digraph) return spelling.text;
  return {};
}

std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view text, bool digraphs) noexcept {
  for (const auto &spelling : punct_spellings) {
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
  case lex::category_of(CCategory::Marker): return fmt::format("Marker({})", tok.text);
  default: return fmt::format("Invalid({})", tok.text);
  }
}

std::optional<Keyword> classify_keyword(std::string_view text, const CompileOptions &options) noexcept {
  const auto it = std::ranges::lower_bound(keywords, text, {}, &KeywordEntry::text);
  if (it == std::end(keywords) || it->text != text) return std::nullopt;
  if ((it->min_std && options.std >= *it->min_std) || (it->gnu_reserved && options.gnu_keywords)) return it->kind;
  return std::nullopt;
}

bool is_type_keyword(Keyword kind) noexcept { return kind >= Keyword::Void && kind <= Keyword::AutoType; }

} // namespace pepp::tc::c
