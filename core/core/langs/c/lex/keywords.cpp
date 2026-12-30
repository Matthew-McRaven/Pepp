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

#include "core/langs/c/lex/keywords.hpp"
#include <limits>
#include "core/langs/c/options.hpp"

namespace pepp::tc::c {
namespace {

// An identifier name reserved as a keyword in one or more dialects.
struct KeywordEntry {
  static constexpr LangStandard no_standard = static_cast<LangStandard>(std::numeric_limits<u8>::max());

  std::string_view name;
  Keyword kind;
  // The earliest standard reserving the name. GNU-only names use no_standard.
  LangStandard min_std = LangStandard::C89;
  // Reserve the name whenever GNU keywords are enabled.
  bool gnu_reserved = false;
};

constexpr KeywordEntry keywords[] = {
    {"_Alignas", Keyword::Alignas},
    {"_Alignof", Keyword::Alignof},
    {"_Atomic", Keyword::Atomic},
    {"_BitInt", Keyword::BitInt},
    {"_Bool", Keyword::Bool},
    {"_Complex", Keyword::Complex},
    {"_Countof", Keyword::Countof},
    {"_Decimal128", Keyword::Decimal128},
    {"_Decimal32", Keyword::Decimal32},
    {"_Decimal64", Keyword::Decimal64},
    {"_Defer", Keyword::Defer},
    {"_Generic", Keyword::Generic},
    {"_Imaginary", Keyword::Imaginary},
    {"_Noreturn", Keyword::Noreturn},
    {"_Static_assert", Keyword::StaticAssert},
    {"_Thread_local", Keyword::ThreadLocal},
    {"__FUNCTION__", Keyword::Func},
    {"__alignof", Keyword::Alignof},
    {"__alignof__", Keyword::Alignof},
    {"__asm", Keyword::Asm},
    {"__asm__", Keyword::Asm},
    {"__attribute", Keyword::Attribute},
    {"__attribute__", Keyword::Attribute},
    {"__auto_type", Keyword::AutoType},
    {"__builtin_offsetof", Keyword::Offsetof},
    {"__builtin_va_arg", Keyword::VaArg},
    {"__builtin_va_copy", Keyword::VaCopy},
    {"__builtin_va_end", Keyword::VaEnd},
    {"__builtin_va_start", Keyword::VaStart},
    {"__const", Keyword::Const},
    {"__const__", Keyword::Const},
    {"__func__", Keyword::Func},
    {"__inline", Keyword::Inline},
    {"__inline__", Keyword::Inline},
    {"__label__", Keyword::Label},
    {"__restrict", Keyword::Restrict},
    {"__restrict__", Keyword::Restrict},
    {"__signed", Keyword::Signed},
    {"__signed__", Keyword::Signed},
    {"__thread", Keyword::ThreadLocal},
    {"__typeof", Keyword::Typeof},
    {"__typeof__", Keyword::Typeof},
    {"__typeof_unqual", Keyword::TypeofUnqual},
    {"__typeof_unqual__", Keyword::TypeofUnqual},
    {"__volatile", Keyword::Volatile},
    {"__volatile__", Keyword::Volatile},
    {"alignas", Keyword::Alignas, LangStandard::C23},
    {"alignof", Keyword::Alignof, LangStandard::C23},
    {"asm", Keyword::Asm, KeywordEntry::no_standard, true},
    {"auto", Keyword::Auto},
    {"bool", Keyword::Bool, LangStandard::C23},
    {"break", Keyword::Break},
    {"case", Keyword::Case},
    {"char", Keyword::Char},
    {"const", Keyword::Const},
    {"constexpr", Keyword::Constexpr, LangStandard::C23},
    {"continue", Keyword::Continue},
    {"default", Keyword::Default},
    {"do", Keyword::Do},
    {"double", Keyword::Double},
    {"else", Keyword::Else},
    {"enum", Keyword::Enum},
    {"extern", Keyword::Extern},
    {"false", Keyword::False, LangStandard::C23},
    {"float", Keyword::Float},
    {"for", Keyword::For},
    {"goto", Keyword::Goto},
    {"if", Keyword::If},
    {"inline", Keyword::Inline, LangStandard::C99, true},
    {"int", Keyword::Int},
    {"long", Keyword::Long},
    {"nullptr", Keyword::Nullptr, LangStandard::C23},
    {"register", Keyword::Register},
    {"restrict", Keyword::Restrict, LangStandard::C99},
    {"return", Keyword::Return},
    {"short", Keyword::Short},
    {"signed", Keyword::Signed},
    {"sizeof", Keyword::Sizeof},
    {"static", Keyword::Static},
    {"static_assert", Keyword::StaticAssert, LangStandard::C23},
    {"struct", Keyword::Struct},
    {"switch", Keyword::Switch},
    {"thread_local", Keyword::ThreadLocal, LangStandard::C23},
    {"true", Keyword::True, LangStandard::C23},
    {"typedef", Keyword::Typedef},
    {"typeof", Keyword::Typeof, LangStandard::C23, true},
    {"typeof_unqual", Keyword::TypeofUnqual, LangStandard::C23},
    {"union", Keyword::Union},
    {"unsigned", Keyword::Unsigned},
    {"void", Keyword::Void},
    {"volatile", Keyword::Volatile},
    {"while", Keyword::While},
};
static_assert(std::size(keywords) <= std::numeric_limits<u8>::max());

std::optional<Keyword> reserved_keyword(const KeywordEntry &entry, const CompileOptions &options) noexcept {
  if (options.std >= entry.min_std || (entry.gnu_reserved && options.gnu_keywords))
    return entry.kind;
  return std::nullopt;
}

} // namespace

std::optional<Keyword> KeywordTable::classify(IdentID id, const CompileOptions &options) const {
  if (id.value >= _keyword_indices.size() || _keyword_indices[id.value] == 0) return std::nullopt;
  return reserved_keyword(keywords[_keyword_indices[id.value] - 1], options);
}

void KeywordTable::seed_identifiers() {
  _keyword_indices.clear();
  for (u8 index = 0; const auto &entry : keywords) {
    const IdentID id = _idents.intern(entry.name);
    if (id.value >= _keyword_indices.size()) _keyword_indices.resize(id.value + 1);
    _keyword_indices[id.value] = ++index;
  }
}

} // namespace pepp::tc::c
