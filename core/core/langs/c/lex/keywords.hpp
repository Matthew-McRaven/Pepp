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
 */
#pragma once

#include <algorithm>
#include <optional>
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token_enum.hpp"

namespace pepp::tc::c {

// Associate the text of a keyword with its enumerated value.
struct KeywordEntry {
  std::string_view text;
  Keyword kind;
  // The earliest standard reserving the keyword, or nullopt if only options.gnu_keywords reserves it.
  std::optional<CStd> min_std;
  // Reserves the keyword in every standard when options.gnu_keywords is set.
  bool gnu_reserved = false;
};

// Sorted by byte order for std::ranges::lower_bound.
inline constexpr KeywordEntry keywords[] = {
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

} // namespace pepp::tc::c
